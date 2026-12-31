using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using System.Runtime.InteropServices;
using System.Windows.Threading;

class Input {
    public string Id="", Name;
    public bool Enabled=true;
    public static List<Input> Devices(){
        var system=new Input{Name=Ui.T("System default","Системный по умолчанию")};
        var devices=new List<Input>{system};
        using(var p=Process.Start(Pack.ProcessInfo("--devices","."))){
            string line;
            while((line=p.StandardOutput.ReadLine())!=null){
                string[] fields=line.Split('\t');
                if(fields.Length!=3) continue;
                if(fields[0]=="2") system.Name+=" · "+fields[2];
                devices.Add(new Input{Enabled=fields[0]!="0",Id=fields[1],Name=fields[2]});
            }
        }
        return devices;
    }
}

// One event channel per process. The UI ignores callbacks from a replaced engine.
sealed class Engine : IDisposable {
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window,int msg,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr window,out int pid);
    Process process;
    IntPtr window;
    readonly Dispatcher dispatcher;
    readonly Action<string> message;
    public bool Busy {get;private set;}
    public const string LogName="diagnostics.log";
    static readonly object logLock=new object();
    static readonly Regex diagnostic=new Regex(@"\Adiag \d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d{3} pid=\d+ session=\d+ [a-z_]+ ms=\d+\z");
    public static bool SaveDiagnostic(string line){
        if(line.Length>192 || !diagnostic.IsMatch(line))return false;
        try{
            lock(logLock){
                var file=new FileInfo(LogName);
                if(file.Exists && file.Length+line.Length+2>512*1024){
                    File.Delete(LogName+".1");
                    File.Move(LogName,LogName+".1");
                }
                File.AppendAllText(LogName,line.Substring(5)+Environment.NewLine);
            }
            return true;
        }catch(IOException){return false;}
        catch(UnauthorizedAccessException){return false;}
    }
    volatile bool logEnabled;
    public void EnableDiagnostics(bool enabled){
        logEnabled=enabled;
        Command(enabled?"L":"D");
    }
    public bool Connected {get{return window!=IntPtr.Zero;}}
    bool noticeOnly;
    public bool Ready {get{return Connected && !noticeOnly;}}
    public Engine(Dispatcher d,Action<string> handler){dispatcher=d;message=handler;}
    public async Task<int> Start(Preferences p){
        Dispose();
        noticeOnly=!Pack.Find(p.Pack).Installed;
        string mode=noticeOnly?"--host-empty":p.Hold?"--host-hold":"--host";
        var info=Pack.ProcessInfo(mode+" "+p.Pack+" "+p.Language+" 0 "+p.Key+" "+Process.GetCurrentProcess().Id,".");
        info.RedirectStandardInput=true;
        logEnabled=p.Diagnostics;
        info.EnvironmentVariables["VOX_UI_LANGUAGE"]=Ui.Language;
        info.EnvironmentVariables["VOX_DIAGNOSTICS"]=logEnabled?"1":"0";
        info.EnvironmentVariables["VOX_DENOISE"]=p.Denoise?"1":"0";
        info.EnvironmentVariables["VOX_INPUT_ID"]=p.Device;
        info.EnvironmentVariables["VOX_IDLE_MINUTES"]=p.UnloadMinutes.ToString();
        info.EnvironmentVariables["VOX_PAUSE_MS"]=p.PauseMs.ToString();
        info.EnvironmentVariables["VOX_TERMS"]=p.UseDictionary?p.Terms:"";
        info.EnvironmentVariables["VOX_RULES"]=p.RuleConfig();
        info.EnvironmentVariables["VOX_OUTPUT"]=p.KeyboardInput?"keyboard":p.KeepDictation?"keep":"restore";
        var child=process=Process.Start(info);
        var hello=child.StandardOutput.ReadLineAsync();
        if(await Task.WhenAny(hello,Task.Delay(10000))!=hello){Dispose();return 2;}
        if(child!=process) return 2;
        string first=await hello;
        long handle;
        if(first==null || !first.StartsWith("ready ") || !long.TryParse(first.Substring(6),out handle)){
            int code=child.WaitForExit(800)?child.ExitCode:2;
            Dispose();
            return code==4?4:2;
        }
        window=new IntPtr(handle);
        Watch(child);
        return 0;
    }
    async void Watch(Process child){
        try {
            string line;
            while(child==process && (line=await child.StandardOutput.ReadLineAsync().ConfigureAwait(false))!=null){
                string received=line;
                if(line.StartsWith("diag ",StringComparison.Ordinal)){
                    if(child!=process || !logEnabled)continue;
                    if(await Task.Run(()=>SaveDiagnostic(received)).ConfigureAwait(false))continue;
                    logEnabled=false;
                    received="log-error";
                }
                await dispatcher.InvokeAsync(new Action(()=>{
                    if(child!=process) return;
                    if(received=="idle") Busy=false;
                    if(received=="record"||received=="test"||received=="decode") Busy=true;
                    message(received);
                }));
            }
        } catch(ObjectDisposedException){} catch(System.IO.IOException){}
        await dispatcher.InvokeAsync(new Action(()=>{
            if(process==child){Dispose();message("failure");}
        }));
    }
    public void Command(string key){
        if(Connected && !process.HasExited){process.StandardInput.Write(key);process.StandardInput.Flush();}
    }
    public void Dispose(){
        var child=process;
        process=null;
        if(child==null) return;
        int pid;
        if(window!=IntPtr.Zero && GetWindowThreadProcessId(window,out pid)!=0 && pid==child.Id)
            PostMessage(window,16,IntPtr.Zero,IntPtr.Zero);
        window=IntPtr.Zero;
        Busy=false;
        if(!child.WaitForExit(900)) child.Kill();
        child.Dispose();
    }
}
