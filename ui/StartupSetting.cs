using System;
using System.IO;
using System.Reflection;
using System.Security;
using Microsoft.Win32;

sealed class StartupSetting {
    const string Name="VoxDesktop";
    readonly string path,command;
    public StartupSetting(bool qa){
        path=qa ? @"Software\Vox-QA\Startup" : @"Software\Microsoft\Windows\CurrentVersion\Run";
        command="\""+Assembly.GetExecutingAssembly().Location+"\" --startup";
    }

    // The Windows entry is the only source of truth. Reading never creates a key.
    public bool? State(bool? change=null){
        try{
            using(var key=change==true ? Registry.CurrentUser.CreateSubKey(path)
                                       : Registry.CurrentUser.OpenSubKey(path,change.HasValue)){
                if(key==null)return false;
                if(change==true){
                    if(command.Length>260)return null;
                    key.SetValue(Name,command,RegistryValueKind.String);
                } else if(change==false && Matches(key))key.DeleteValue(Name,false);
                return Matches(key);
            }
        } catch(UnauthorizedAccessException){return null;}
          catch(SecurityException){return null;}
          catch(IOException){return null;}
    }
    bool Matches(RegistryKey key){
        return string.Equals(key.GetValue(Name) as string,command,StringComparison.OrdinalIgnoreCase);
    }
}
