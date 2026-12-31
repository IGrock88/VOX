using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Xml.Serialization;

public class Preferences {
    public string Pack="en-ru-uk", Language="ru", Key="Ctrl+Alt+Space", Device="";
    public string InterfaceLanguage;
    public bool History=true, Hold=false;
    public bool ShowResultNotice=true, Diagnostics=false;
    public bool KeyboardInput=false, KeepDictation=false;
    public bool Denoise=true;
    public int PauseMs=0, UnloadMinutes=0;
    public bool UseDictionary=false, UseRules=false, Fillers=true, Repetitions=true, Commands=true, Substitutions=true;
    public string Terms="", Replacements="";
    public string RuleConfig(){
        if(!UseRules)return "";
        return (Fillers?"F":"")+(Repetitions?"R":"")+(Commands?"C":"")+(Substitutions?"S\n"+Replacements:"");
    }
    public int Days=30;
    static readonly XmlSerializer Format=new XmlSerializer(typeof(Preferences));
    const string FileName="settings.xml";
    public static Preferences Read() {
        if(File.Exists(FileName)){
            try {using(var f=File.OpenRead(FileName)) return (Preferences)Format.Deserialize(f);}
            catch(InvalidOperationException){File.Move(FileName,FileName+"."+Guid.NewGuid());}
        }
        return new Preferences();
    }
    public Preferences Clone(){return (Preferences)MemberwiseClone();}
    public void Save(){
        using(var f=File.Create(FileName+".tmp")) Format.Serialize(f,this);
        if(File.Exists(FileName)) File.Replace(FileName+".tmp",FileName,null);
        else File.Move(FileName+".tmp",FileName);
    }
}

class Entry {
    public long Id;
    public DateTime When;
    public int Duration;
    public string Language, Text, Original;
}

sealed class Store : IDisposable {
    const string Dll="winsqlite3.dll";
    [DllImport(Dll,CharSet=CharSet.Unicode,ExactSpelling=true)] static extern int sqlite3_open16(string file,out IntPtr db);
    [DllImport(Dll)] static extern int sqlite3_close(IntPtr db);
    [DllImport(Dll,CharSet=CharSet.Unicode,ExactSpelling=true)] static extern int sqlite3_prepare16_v2(IntPtr db,string sql,int n,out IntPtr cmd,IntPtr tail);
    [DllImport(Dll,CharSet=CharSet.Unicode,ExactSpelling=true)] static extern int sqlite3_bind_text16(IntPtr cmd,int i,string s,int n,IntPtr copy);
    [DllImport(Dll)] static extern int sqlite3_step(IntPtr cmd);
    [DllImport(Dll)] static extern int sqlite3_finalize(IntPtr cmd);
    [DllImport(Dll)] static extern long sqlite3_column_int64(IntPtr cmd,int index);
    [DllImport(Dll)] static extern IntPtr sqlite3_column_text16(IntPtr cmd,int index);
    IntPtr db;
    public Store(){
        if(sqlite3_open16("history.sqlite",out db)!=0) throw new IOException(Ui.T("Could not open history","Не удалось открыть историю"));
        try{
            Query("PRAGMA secure_delete=ON");
            Query("CREATE TABLE IF NOT EXISTS history(id INTEGER PRIMARY KEY, utc INTEGER, ms INTEGER, lang TEXT, phrase TEXT, original TEXT)");
            IntPtr stmt;
            if(sqlite3_prepare16_v2(db,"PRAGMA table_info(history)",-1,out stmt,IntPtr.Zero)!=0)throw new IOException();
            bool found=false;
            try {
                while(sqlite3_step(stmt)==100)
                    if(Marshal.PtrToStringUni(sqlite3_column_text16(stmt,1))=="original")found=true;
            }finally{sqlite3_finalize(stmt);}
            if(!found)Query("ALTER TABLE history ADD COLUMN original TEXT");
        }catch{Dispose();throw;}
    }
    public void Dispose(){if(db!=IntPtr.Zero) sqlite3_close(db);db=IntPtr.Zero;}
    List<Entry> Query(string sql,params string[] args){
        IntPtr stmt;
        if(sqlite3_prepare16_v2(db,sql,-1,out stmt,IntPtr.Zero)!=0) throw new IOException(Ui.T("History database error","Ошибка базы истории"));
        try {
            for(int i=0;i<args.Length;i++)
                if(sqlite3_bind_text16(stmt,i+1,args[i],-1,new IntPtr(-1))!=0) throw new IOException();
            var rows=new List<Entry>();
            int rc;
            while((rc=sqlite3_step(stmt))==100){
                if(!sql.StartsWith("SELECT")) continue;
                rows.Add(new Entry{Id=sqlite3_column_int64(stmt,0),
                    When=new DateTime(sqlite3_column_int64(stmt,1),DateTimeKind.Utc).ToLocalTime(),
                    Duration=(int)sqlite3_column_int64(stmt,2),
                    Language=Marshal.PtrToStringUni(sqlite3_column_text16(stmt,3)),
                    Text=Marshal.PtrToStringUni(sqlite3_column_text16(stmt,4)),
                    Original=Marshal.PtrToStringUni(sqlite3_column_text16(stmt,5))});
            }
            if(rc!=101) throw new IOException(Ui.T("Could not update history","Не удалось изменить историю"));
            return rows;
        } finally {sqlite3_finalize(stmt);}
    }
    public bool Add(Preferences p,int ms,string text,string original=null){
        if(!p.History || String.IsNullOrWhiteSpace(text))return false;
        Query("INSERT INTO history(utc,ms,lang,phrase,original) VALUES(?,?,?,?,NULLIF(?,''))",
            DateTime.UtcNow.Ticks.ToString(),ms.ToString(),p.Language,text,original==text?"":original??"");
        return true;
    }
    public void Prune(int days){
        if(days>0) Query("DELETE FROM history WHERE utc < ?",DateTime.UtcNow.AddDays(-days).Ticks.ToString());
    }
    public void Delete(long id){Query("DELETE FROM history WHERE id=?",id.ToString());}
    public void Clear(){Query("DELETE FROM history");}
    public IEnumerable<Entry> Search(string word){
        return Query("SELECT id,utc,ms,lang,phrase,original FROM history ORDER BY id DESC")
            .Where(x=>x.Text.IndexOf(word,StringComparison.OrdinalIgnoreCase)>=0 ||
                (x.Original!=null && x.Original.IndexOf(word,StringComparison.OrdinalIgnoreCase)>=0));
    }
}
