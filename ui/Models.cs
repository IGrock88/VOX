using System;
using System.IO;
using System.Linq;
using System.IO.Compression;
using System.Net.Http;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;
using System.Collections.Generic;
using System.Diagnostics;

class Pack {
    public readonly string Id, Hash;
    readonly Func<string> name;
    public string Name {get{return name();}}
    public readonly long Bytes;
    public readonly string[] Codes;
    public const string Rev="c2e03f26442ab2e4b9e14c3919a85eede2f86d84";
    public const string Vad="silero_vad.onnx";
    public const string VadHash="4F4FD094F7D05A852D037C5C190C91FD2C0B87047F4F788DA63AD7322E7FBC13";
    public static readonly Pack[] All={
        new Pack("en-ru-uk",33400935,"5215D4E6C90B9C119F1267862D83833BA5B6EA9C28C5DF4EBEFE4265E26F2F53",()=>Ui.T("Russian, English, Ukrainian","Русский, английский, украинский")),
        new Pack("fr-de",32274593,"BAD824503AE2250ABAB9004E36E863746E540209E01200A2294314E185A6B226",()=>Ui.T("French, German","Французский, немецкий")),
        new Pack("kk-ky",37766871,"8CEBF29C2F128FBBEED46A93681F47303DC80D0418A723671BA56FE2C2DA1F06",()=>Ui.T("Kazakh, Kyrgyz","Казахский, кыргызский")),
        new Pack("en-es-it-pt",32201841,"7F2DCFCF16ABD076769291AFF538AFA48AE08697C1EC69B90C7B9896F28B2E20",()=>Ui.T("Spanish, Italian, Portuguese, English","Испанский, итальянский, португальский, английский"))
    };
    public static Dictionary<string,string> Names {get{return new Dictionary<string,string>{
        {"ru",Ui.T("Russian","Русский")},{"en",Ui.T("English","Английский")},{"uk",Ui.T("Ukrainian","Украинский")},{"de",Ui.T("German","Немецкий")},{"fr",Ui.T("French","Французский")},
        {"kk",Ui.T("Kazakh","Казахский")},{"ky",Ui.T("Kyrgyz","Кыргызский")},{"es",Ui.T("Spanish","Испанский")},{"it",Ui.T("Italian","Итальянский")},{"pt",Ui.T("Portuguese","Португальский")}
    };}}
    Pack(string id,long bytes,string sha,Func<string> name){
        Id=id; Bytes=bytes; Hash=sha; Codes=id.Split('-'); this.name=name;
    }
    public string FileName {get{return Id+".tzf";}}
    public bool Installed {get{return File.Exists(".local/"+FileName)&&File.Exists(".local/"+Vad);}}
    public static Pack Find(string id){return All.FirstOrDefault(x=>x.Id==id);}
    public static string Engine {get{return Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"VoxCore.exe");}}
    public static ProcessStartInfo ProcessInfo(string args,string dir){
        return new ProcessStartInfo(Engine,args){WorkingDirectory=Path.GetFullPath(dir),CreateNoWindow=true,
            UseShellExecute=false,RedirectStandardOutput=true,StandardOutputEncoding=System.Text.Encoding.UTF8};
    }
    static string Archive(string file){return Path.Combine(AppDomain.CurrentDomain.BaseDirectory,"Packages",file+".gz");}
    public bool Bundled {get{return File.Exists(Archive(FileName)) && File.Exists(Archive(Vad));}}
    static async Task Fetch(string file,long size,string sha,string output,CancellationToken token,Action<int> progress){
        if(File.Exists(Archive(file))){
            Expand(Archive(file),sha,output,token);progress((int)size);return;
        }
        string url="https://raw.githubusercontent.com/dkaraush/tinyasr/"+Rev+"/models/"+file+".gz";
        using(var http=new HttpClient())
        using(var response=await http.GetAsync(url,HttpCompletionOption.ResponseHeadersRead,token)){
            response.EnsureSuccessStatusCode();
            using(var input=await response.Content.ReadAsStreamAsync())
            using(var temp=File.Create(output+".gz"))
            using(token.Register(()=>input.Dispose())){
                byte[] buffer=new byte[65536]; int n; long total=0;
                while((n=await input.ReadAsync(buffer,0,buffer.Length,token))>0){
                    if((total+=n)>size) throw new InvalidDataException();
                    await temp.WriteAsync(buffer,0,n,token);
                    progress(n);
                }
            }
        }
        Expand(output+".gz",sha,output,token);
    }
    public static void Expand(string file,string sha,string output,CancellationToken token){
        using(var h=SHA256.Create())
        using(var f=File.OpenRead(file)){
            if(BitConverter.ToString(h.ComputeHash(f)).Replace("-","")!=sha) throw new InvalidDataException(Ui.T("Checksum","Контрольная сумма"));
            token.ThrowIfCancellationRequested();
            f.Position=0;
            using(var zip=new GZipStream(f,CompressionMode.Decompress))
            using(var dest=File.Create(output)) zip.CopyTo(dest);
        }
    }
    static void Publish(string from,string to){
        if(File.Exists(to)) File.Replace(from,to,null);
        else File.Move(from,to);
    }
    public async Task Install(CancellationToken token,IProgress<int> progress){
        string stage=Path.GetFullPath(".local/setup-"+Guid.NewGuid().ToString("N"));
        string dir=Directory.CreateDirectory(stage+"/.local").FullName+"/";
        try {
            long sum=0;
            Action<int> update=n=>progress.Report((int)((sum+=n)*99/(Bytes+1936861)));
            await Fetch(FileName,Bytes,Hash,dir+FileName,token,update);
            await Fetch(Vad,1936861,VadHash,dir+Vad,token,update);
            token.ThrowIfCancellationRequested();
            using(var check=Process.Start(ProcessInfo("--probe "+Id+" "+Codes[0]+" 0 test 0",stage))){
                if(!check.WaitForExit(15000)){check.Kill();throw new TimeoutException();}
                if(check.ExitCode!=0) throw new InvalidDataException();
            }
            token.ThrowIfCancellationRequested();
            Publish(dir+Vad,".local/"+Vad);
            Publish(dir+FileName,".local/"+FileName);
            progress.Report(100);
        } finally {
            foreach(var name in new[]{Vad,FileName,Vad+".gz",FileName+".gz"}) File.Delete(dir+name);
            Directory.Delete(dir);
            Directory.Delete(stage);
        }
    }
}
