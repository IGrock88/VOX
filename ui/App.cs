using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Threading;
using Forms=System.Windows.Forms;

partial class Vox {
    static string[] Titles {get{return new[]{Ui.T("Dictation","Диктовка"),Ui.T("History","История"),Ui.T("Languages","Яз. пакеты"),Ui.T("Settings","Настройки"),Ui.T("Processing","Обработка")};}}
    static readonly string[] Symbols={"\uE720","\uE81C","\uE896","\uE713","\uE70F"};
    Window win;
    StackPanel content,nav;
    TextBlock heading,badge,status,foot;
    Forms.NotifyIcon tray;
    Forms.ToolStripItem clipboardItem;
    Preferences prefs;
    Store db;
    Engine engine;
    List<Input> devices;
    bool switching,quitting,learning;
    int page;
    string last="", feedback="", search="";
    Func<string> problemText;
    string problem {get{return problemText==null?"":problemText();}}
    Pack downloading;
    CancellationTokenSource cancel;
    int percent;
    static readonly string Mint="#52D99A", Dim="#9BAFA4", White="#E2EBE6";
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr hwnd,int attr,ref int value,int size);
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr ctx);
    [DllImport("user32.dll")] static extern IntPtr SendMessageW(IntPtr hwnd,int message,IntPtr wParam,IntPtr lParam);
    static Mutex instance;
    static EventWaitHandle wake;
    static string profile;

    [STAThread]
    static int Main(string[] args) {
        System.Net.ServicePointManager.SecurityProtocol=System.Net.SecurityProtocolType.Tls12;
        SetProcessDpiAwarenessContext(new IntPtr(-4));
        bool qa=args.Contains("--qa");
        bool startup=args.Contains("--startup");
        profile=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),qa?"Vox-QA":"Vox");
        string id=qa?"VoxQA":"VoxDesktop";
        bool first;
        instance=new Mutex(true,@"Local\"+id,out first);
        wake=new EventWaitHandle(false,EventResetMode.AutoReset,@"Local\"+id+"Show");
        if(!first){if(!startup)wake.Set();return 0;}
        Directory.CreateDirectory(Path.Combine(profile,".local"));
        Directory.SetCurrentDirectory(profile);
        var app=new Application{ShutdownMode=ShutdownMode.OnExplicitShutdown};
        app.DispatcherUnhandledException+=(s,e)=>{
            e.Handled=true;
            if(qa) File.WriteAllText("error.txt",e.Exception.GetType()+"\n"+e.Exception.StackTrace);
            else MessageBox.Show(Ui.T("Could not complete the operation. Check access to your local Vox files.","Не удалось выполнить операцию. Проверьте доступ к локальным файлам Vox."),"Vox");
        };
        try {
            var vox=new Vox{startupSetting=new StartupSetting(qa)};
            if(!vox.Init(startup))return 0;
            app.Run();
            GC.KeepAlive(instance);
            return 0;
        } catch(Exception e) {
            if(qa) File.WriteAllText("error.txt",e.ToString());
            else MessageBox.Show(Ui.T("Could not open Vox. ","Не удалось открыть Vox. ")+e.Message,"Vox");
            return 1;
        }
    }
    T Get<T>(string name) where T:class {return win.FindName(name) as T;}
    System.Drawing.Icon SetIcons(Assembly resources){
        using(var stream=resources.GetManifestResourceStream("vox.ico")){
            var icons=new IconBitmapDecoder(stream,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
            win.Icon=Get<Image>("Logo").Source=icons.Frames.OrderByDescending(x=>x.PixelWidth).First();
        }
        var small=new System.Drawing.Icon(resources.GetManifestResourceStream("tray.ico"),Forms.SystemInformation.SmallIconSize);
        win.Loaded+=delegate{
            // WM_SETICON / ICON_SMALL changes only the caption, preserving the large app icon.
            SendMessageW(new WindowInteropHelper(win).Handle,0x0080,IntPtr.Zero,small.Handle);
        };
        win.Closed+=delegate{small.Dispose();};
        return small;
    }
    void CreateWindow(){
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("Shell.xaml"))
            win=(Window)XamlReader.Load(stream);
        win.SourceInitialized+=delegate{
            int v=1;
            DwmSetWindowAttribute(new WindowInteropHelper(win).Handle,20,ref v,4);
        };
        win.MaxHeight=SystemParameters.WorkArea.Height;
        win.MaxWidth=SystemParameters.WorkArea.Width;
        win.Height=Math.Min(win.Height,win.MaxHeight);
        win.Width=Math.Min(win.Width,win.MaxWidth);
        win.Closing+=delegate{if(!quitting)EndCheck();};
        win.Closed+=delegate{
            win=null;
            content=nav=historyList=null;
            heading=badge=status=foot=levelText=downloadLabel=null;
            level=downloadBar=null;testButton=null;output=null;devices=null;
            if(!quitting)Application.Current.Dispatcher.BeginInvoke(DispatcherPriority.ApplicationIdle,
                new Action(()=>{if(win==null)GC.Collect();}));
        };
        SetIcons(Assembly.GetExecutingAssembly());
        content=Get<StackPanel>("ContentPanel"); nav=Get<StackPanel>("Nav");
        heading=Get<TextBlock>("Heading");badge=Get<TextBlock>("Badge");status=Get<TextBlock>("Status");foot=Get<TextBlock>("Foot");
        Get<Button>("Exit").Click+=delegate{Exit();};
        win.PreviewKeyDown+=CaptureKey;
        win.Deactivated+=delegate{if(learning){learning=false;engine.Command("R");Render();}};
        devices=Input.Devices();
        Render();
    }
    bool Init(bool startup){
        prefs=Preferences.Read();
        var pack=Pack.Find(prefs.Pack);
        if(pack==null || !pack.Codes.Contains(prefs.Language)){
            prefs.Pack="en-ru-uk";prefs.Language="ru";
        }
        Ui.Set(prefs.InterfaceLanguage);
        if(!startup && !EnsureLanguage())return false;
        var trayIcon=new System.Drawing.Icon(Assembly.GetExecutingAssembly().GetManifestResourceStream("tray.ico"),Forms.SystemInformation.SmallIconSize);
        db=new Store();
        db.Prune(prefs.Days);
        engine=new Engine(Application.Current.Dispatcher,OnMessage);
        tray=new Forms.NotifyIcon{Icon=trayIcon};
        var menu=new Forms.ContextMenuStrip();
        openItem=menu.Items.Add("",null,delegate{Open();});
        clipboardItem=menu.Items.Add("",null,delegate{Copy(last);});
        clipboardItem.Enabled=false;
        exitItem=menu.Items.Add("",null,delegate{Exit();});
        tray.ContextMenuStrip=menu;
        TranslateTray();
        tray.MouseClick+=(s,e)=>{if(e.Button==Forms.MouseButtons.Left) Open();};
        tray.Visible=true;
        var timer=new DispatcherTimer{Interval=TimeSpan.FromMilliseconds(400)};
        timer.Tick+=delegate{if(wake.WaitOne(0)) Open();};
        timer.Start();
        var expiry=new DispatcherTimer{Interval=TimeSpan.FromMinutes(10)};
        expiry.Tick+=delegate{db.Prune(prefs.Days);if(page==1) RefreshHistory();};
        expiry.Start();
        page=Active.Installed?0:2;
        if(!startup){CreateWindow();Intro();}
        if(Active.Installed) Apply(prefs);
        return true;
    }
    Pack Active {get{return Pack.Find(prefs.Pack);}}
    void Open(){if(!EnsureLanguage())return;if(win==null)CreateWindow();else Render();win.Show();win.WindowState=WindowState.Normal;win.Activate();}
    void Exit(){
        if(quitting) return;
        if(cancel!=null){cancel.Cancel();closeAfterDownload=true;return;}
        EndCheck();
        quitting=true;
        engine.Dispose();
        tray.Visible=false;tray.Icon.Dispose();tray.Dispose();
        db.Dispose();
        Application.Current.Shutdown();
    }
    bool closeAfterDownload;
    void Copy(string text){
        if(String.IsNullOrEmpty(text)) return;
        try {Clipboard.SetText(text);Say(Ui.T("Copied to clipboard","Скопировано в буфер обмена"));}
        catch(COMException){Say(Ui.T("Clipboard is busy. Try again.","Буфер обмена занят. Попробуйте ещё раз."));}
    }
    void Say(string text){feedback=text;Footer();}
    void Footer(){
        if(status==null)return;
        status.Text=feedback.Length>0?feedback:problem.Length>0?problem:
            (Active.Installed?Pack.Names[prefs.Language]+"   ·   "+prefs.Key:Ui.T("Install a language pack","Установите языковой пакет"));
        status.ToolTip=status.Text;
        foot.Text="TinyASR   ·   "+(Active.Installed?prefs.Pack.ToUpperInvariant():"Vox");
        badge.Text="●  "+(switching?Ui.T("Loading","Загрузка"):engine.Busy?Ui.T("Dictation","Диктовка"):engine.Ready?Ui.T("Ready","Готово"):problem.Length>0?Ui.T("Error","Ошибка"):Ui.T("No pack","Нет пакета"));
    }
    void OnMessage(string line){
        if(quitting) return;
        if(line=="log-error"){Say(Ui.T("Could not write the log. Check access to the Vox folder.","Не удалось записать журнал. Проверьте доступ к папке Vox."));return;}
        if(line=="conflict"){problemText=()=>Ui.T("That shortcut is in use. Choose another.","Сочетание занято. Выберите другое.");Say("");return;}
        if(line.StartsWith("level ")){ShowLevel(line.Substring(6));return;}
        if(line=="model-error"){problemText=()=>Ui.T("Could not load the model. Check the language pack and try again.","Не удалось загрузить модель. Проверьте языковой пакет и повторите диктовку.");Say("");return;}
        if(line=="test" || line=="record")problemText=null;
        if(line=="test"){testing=true;Say(Ui.T("Test recording · Esc to cancel","Запись теста · Esc для отмены"));}
        else if(line.StartsWith("sample ")){
            sample=line.Substring(7).Replace('\u001e','\n');
            if(output!=null)output.Text=sample;
        }
        else if(line=="record"){StopMeter();last="";clipboardItem.Enabled=false;Say(Ui.T("Recording","Идёт запись"));}
        else if(line=="decode") Say(Ui.T("Transcribing…","Распознавание…"));
        else if(line=="restore-failed") Say(Ui.T("Could not restore the clipboard","Не удалось восстановить буфер обмена"));
        else if(line=="idle"){if(testing || last.Length==0) Say("");testing=false;}
        else if(line=="failure"){problemText=()=>Ui.T("The speech engine stopped. Start it again.","Движок остановлен. Запустите его снова.");Say("");}
        else if(line.StartsWith("sent ") || line.StartsWith("manual ")){
            var fields=line.Split(new[]{' '},3);
            var versions=fields[2].Split(new[]{'\t'},2);
            last=versions.Last().Replace('\u001e','\n');
            clipboardItem.Enabled=true;
            Say(fields[0]=="sent"?Ui.T("Text sent to the active field","Текст передан в поле"):Ui.T("Copy your text from Vox or the tray","Скопируйте текст в окне Vox или в трее"));
            bool saved=false;
            try {saved=db.Add(prefs,int.Parse(fields[1]),last,versions.Length==2?versions[0]:null);}
            catch(IOException){Say(Ui.T("Could not save history. Copy your text from the tray.","Не удалось сохранить историю. Текст доступен в трее."));}
            if(prefs.ShowResultNotice)engine.Command(saved?"H":"N");
            else if(fields[0]=="manual")engine.Command("F");
        }
        Footer();
        if(page==0 || page==3 || (page==2 && line=="idle")) Render();
        if(page==1) RefreshHistory();
    }
    async void Apply(Preferences next,bool monitor=false){
        if(switching || engine.Busy){Say(Ui.T("Wait for dictation to finish","Дождитесь завершения диктовки"));return;}
        switching=true;feedback="";problemText=null;Footer();
        bool restore=engine.Ready;
        try {
            int code=0;
            if(Pack.Find(next.Pack).Installed) code=await engine.Start(next);
            else engine.Dispose();
            if(quitting) return;
            if(code==0){
                prefs=next;
                prefs.Save();
                if(page==4)feedback=Ui.T("Processing settings saved","Настройки обработки сохранены");
            } else {
                Func<string> reason=()=>code==4?Ui.T("That shortcut is in use. Choose another.","Сочетание занято. Выберите другое."):Ui.T("Could not load the language pack. Reinstall it.","Не удалось загрузить пакет. Переустановите его.");
                if(restore && await engine.Start(prefs)==0) feedback=reason();
                else problemText=reason;
            }
        } finally {switching=false;if(!quitting){Render();if(monitor && prefs==next)StartMeter();}}
    }
    void CaptureKey(object sender,KeyEventArgs e){
        if(!learning) return;
        e.Handled=true;
        Key key=e.Key==Key.System?e.SystemKey:e.Key;
        if(key==Key.Escape){learning=false;engine.Command("R");Say("");Render();return;}
        if(key==Key.LeftCtrl||key==Key.RightCtrl||key==Key.LeftAlt||key==Key.RightAlt||
           key==Key.LeftShift||key==Key.RightShift||key==Key.LWin||key==Key.RWin)return;
        int vk=KeyInterop.VirtualKeyFromKey(key);
        if(!((vk>=65&&vk<=90)||(vk>=48&&vk<=57)||(vk>=112&&vk<=135&&vk!=123)||vk==32)){
            Say(Ui.T("Choose a letter, number, Space or F1–F24, except F12","Выберите букву, цифру, пробел или F1–F24, кроме F12"));return;
        }
        var m=Keyboard.Modifiers;
        string value=(m.HasFlag(ModifierKeys.Control)?"Ctrl+":"")+(m.HasFlag(ModifierKeys.Alt)?"Alt+":"")+
            (m.HasFlag(ModifierKeys.Shift)?"Shift+":"")+(m.HasFlag(ModifierKeys.Windows)?"Win+":"")+
            (vk==32?"Space":vk>=112?"F"+(vk-111):((char)vk).ToString());
        learning=false;
        var next=prefs.Clone();next.Key=value;
        Apply(next);
    }
}
