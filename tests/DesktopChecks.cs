using System;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Collections.Generic;
using System.Threading;
using System.Diagnostics;

class DesktopChecks {
    [STAThread]
    public static void Main(){
        new Application{ShutdownMode=ShutdownMode.OnExplicitShutdown};
        Vox.Check();
    }
}
partial class Vox {
    static void Require(bool condition,string message){
        if(!condition) throw new Exception(message);
    }
    public static void Check(){
        var root=Directory.GetCurrentDirectory();
        var exe=System.Reflection.Assembly.Load(File.ReadAllBytes("dist/Vox.exe"));
        using(var stream=exe.GetManifestResourceStream("intro.zip"))
        using(var intro=new ZipArchive(stream,ZipArchiveMode.Read)){
            Require(intro.Entries.Count==90,"intro length");
            var brightness=new HashSet<long>();
            foreach(var entry in intro.Entries){
                var frame=IntroFrame(entry);
                Require(frame.PixelWidth==640 && frame.PixelHeight==360 && frame.IsFrozen,"intro decoded");
                var stride=(frame.PixelWidth*frame.Format.BitsPerPixel+7)/8;
                var pixels=new byte[stride*frame.PixelHeight];
                frame.CopyPixels(pixels,stride,0);
                long sum=0;
                for(int i=0;i<pixels.Length;i+=97)sum+=pixels[i];
                Require(sum>0,"blank intro frame");
                brightness.Add(sum);
            }
            Require(brightness.Count>1,"static intro");
            Console.WriteLine("OK: 90 embedded intro frames decoded after stream disposal");
        }
        var temp=Directory.CreateDirectory(Path.Combine(root,".local","checks-"+Guid.NewGuid().ToString("N"))).FullName;
        Directory.SetCurrentDirectory(temp);
        Directory.CreateDirectory(".local");
        File.WriteAllText("settings.xml","<Preferences><Key>F9</Key></Preferences>");
        var old=Preferences.Read();
        Require(!Ui.Known(old.InterfaceLanguage) && Ui.Language=="en","legacy profile needs choice");
        Ui.Set("unknown");
        Require(Ui.Language=="en" && !Ui.Known("unknown"),"unsupported language fallback");
        var setup=new Vox{prefs=old.Clone()};
        setup.prefs.Language="uk";
        setup.prefs.Terms="Keep Me";
        foreach(string language in new[]{"en","ru"}){
            setup.prefs.InterfaceLanguage=null;
            Application.Current.Dispatcher.BeginInvoke(System.Windows.Threading.DispatcherPriority.ApplicationIdle,new Action(()=>{
                var body=(StackPanel)setup.picker.Content;
                var buttons=body.Children.OfType<Grid>().Single().Children.OfType<Button>().ToArray();
                Require(buttons[0].IsDefault && buttons[0].Content.ToString()=="English" &&
                    buttons[1].Content.ToString()=="Русский","bilingual picker");
                var shot=new RenderTargetBitmap((int)body.ActualWidth+64,(int)body.ActualHeight+56,96,96,PixelFormats.Pbgra32);
                shot.Render(body);
                var png=new PngBitmapEncoder();png.Frames.Add(BitmapFrame.Create(shot));
                using(var output=File.Create(Path.Combine(root,".local","language-picker.png")))png.Save(output);
                buttons[language=="en"?0:1].RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
            }));
            Require(setup.EnsureLanguage(),"choice");
            setup.prefs=Preferences.Read();
            Require(setup.prefs.InterfaceLanguage==language && setup.prefs.Language=="uk" &&
                setup.prefs.Terms=="Keep Me" && setup.prefs.Key=="F9" && setup.EnsureLanguage(),"restart without prompt");
        }
        using(var locked=File.Open("settings.xml",FileMode.Open,FileAccess.Read,FileShare.Read)){
            Require(!setup.SaveLanguage("en") && Ui.Language=="ru" && setup.prefs.InterfaceLanguage=="ru","write failure");
        }
        File.Delete("settings.xml.tmp");
        Console.WriteLine("OK: language picker, migration, persistence, independent speech settings, write failure");
        Require(!old.Diagnostics && !new Preferences().Diagnostics,"diagnostic default");
        old.Diagnostics=true;old.Save();
        Require(Preferences.Read().Diagnostics,"diagnostic persistence");
        old.Diagnostics=false;
        string example="diag 2026-12-31 13:00:00.001 pid=1 session=9 key_up_raw ms=0";
        Require(!Engine.SaveDiagnostic("manual 4200 private") && !Engine.SaveDiagnostic(example+"\\nprivate") &&
            !File.Exists(Engine.LogName),"reject non-event data");
        File.WriteAllText(Engine.LogName,new string('x',512*1024));
        Require(Engine.SaveDiagnostic(example) && File.Exists(Engine.LogName+".1") &&
            File.ReadAllText(Engine.LogName).Trim()==example.Substring(5),"diagnostic rotation");
        Require(old.UnloadMinutes==0 && new Preferences().UnloadMinutes==0,"idle default");
        foreach(int minutes in new[]{1,2,5,15,30,0}){
            old.UnloadMinutes=minutes;old.Save();
            Require(Preferences.Read().UnloadMinutes==minutes,"idle settings");
        }
        Require(!old.KeyboardInput && !old.KeepDictation && old.Key=="F9","legacy output defaults");
        Require(old.ShowResultNotice && new Preferences().ShowResultNotice,"notice enabled by default");
        Require(old.Denoise && old.PauseMs==0 && !old.UseDictionary && old.RuleConfig()=="","legacy verbatim");
        var tools=new Preferences{Denoise=false,PauseMs=1500,UseRules=true,UseDictionary=true,Terms="Vox\nchrome.exe=OpenSpec",Replacements="кодекс=Codex"};
        tools.Save();
        var saved=Preferences.Read();
        Require(!saved.Denoise && saved.PauseMs==1500 && saved.UseDictionary && saved.Terms.Replace("\r","")==tools.Terms && saved.RuleConfig()=="FRCS\nкодекс=Codex","processing settings");
        var p=new Preferences{Key="F9",Hold=true,Language="uk",Device="input-9",Days=7,KeyboardInput=true,KeepDictation=true,ShowResultNotice=false};
        p.Save();
        var restored=Preferences.Read();
        Require(!restored.ShowResultNotice,"notice disabled after restart");
        Require(restored.KeyboardInput && restored.KeepDictation,"output settings");
        Require(restored.Hold && restored.Key=="F9" && restored.Device=="input-9" && restored.Days==7 && restored.Language=="uk","settings");
        using(var store=new Store()){
            var query=typeof(Store).GetMethod("Query",System.Reflection.BindingFlags.Instance|System.Reflection.BindingFlags.NonPublic);
            foreach(string sql in new[]{"DROP TABLE history","CREATE TABLE history(id INTEGER PRIMARY KEY,utc INTEGER,ms INTEGER,lang TEXT,phrase TEXT)","INSERT INTO history VALUES(1,637000000000000000,500,'ru','Архив')"})
                query.Invoke(store,new object[]{sql,new string[0]});
        }
        using(var store=new Store()){
            Require(store.Search("архив").Single().Original==null,"legacy migration");
            store.Add(p,100,"Первая\nвторая","Исходная фраза");
            Require(store.Search("исходная").Single().Id==store.Search("вторая").Single().Id,"paired search");
            p.History=false;
            Require(!store.Add(p,100,"Один","Два") && store.Search("").Count()==2,"private pair");
            p.History=true;
            store.Clear();
            Console.WriteLine("OK: legacy migration, paired history, settings");
            Require(store.Add(p,1720,"Первая фраза"),"notice includes history");
            store.Add(p,2950,"Тест 'Vox' 42");
            p.History=false;
            Require(!store.Add(p,1050,"Пропустить"),"notice excludes history");
        }
        using(var store=new Store()){
            Require(store.Search("").Count()==2 && store.Search("").First().Duration==2950,"retention");
            Require(store.Search("ФРАЗА").Single().Language=="uk","Unicode search");
            store.Delete(store.Search("Vox").Single().Id);
            Require(store.Search("").Count()==1,"delete");
            store.Prune(7);
            Require(store.Search("").Count()==1,"prune fresh");
            store.Clear();
            Require(!store.Search("").Any(),"clear");
        }
        Console.WriteLine("OK: settings restart, history opt-out, restart, order, search, delete, retention, clear");
        var stage=Path.Combine(root,".local");
        File.WriteAllText("invalid.gz","invalid");
        bool rejected=false;
        try {Pack.Expand("invalid.gz",Pack.VadHash,".local/invalid",CancellationToken.None);}
        catch(InvalidDataException){rejected=true;}
        Require(rejected && !File.Exists(".local/invalid"),"hash");
        Pack.Expand(Path.Combine(stage,Pack.Vad+".gz"),Pack.VadHash,".local/"+Pack.Vad,CancellationToken.None);
        foreach(var m in Pack.All){
            Pack.Expand(Path.Combine(stage,m.FileName+".gz"),m.Hash,".local/"+m.FileName,CancellationToken.None);
            foreach(var c in m.Codes){
                using(var probe=Process.Start(Pack.ProcessInfo("--probe "+m.Id+" "+c+" 0 test 0","."))){
                    Require(probe.WaitForExit(8000)&&probe.ExitCode==0,"probe "+m.Id+" "+c);
                }
            }
        }
        Console.WriteLine("OK: checksum rejection, 4 bundles, 11 language/package combinations");
        var viewer=new Vox{startupSetting=new StartupSetting(true)};
        using(var f=File.OpenRead(Path.Combine(root,"ui","Shell.xaml")))viewer.win=(Window)XamlReader.Load(f);
        var smallIcon=viewer.SetIcons(exe);
        viewer.content=viewer.Get<StackPanel>("ContentPanel");viewer.nav=viewer.Get<StackPanel>("Nav");
        viewer.heading=viewer.Get<TextBlock>("Heading");viewer.badge=viewer.Get<TextBlock>("Badge");
        viewer.foot=viewer.Get<TextBlock>("Foot");viewer.status=viewer.Get<TextBlock>("Status");
        viewer.prefs=new Preferences();viewer.devices=Input.Devices();
        viewer.db=new Store();viewer.engine=new Engine(viewer.win.Dispatcher,viewer.OnMessage);
        viewer.db.Add(viewer.prefs,3650,"Контрольное сообщение для проверки размеров интерфейса.");
        var surface=(Grid)viewer.win.Content;
        foreach(string language in new[]{"en","ru"}){
        Ui.Set(language);
        viewer.devices=Input.Devices();
        foreach(double scale in new[]{1,1.25,1.5}){
            var size=new Size(764,Math.Min(777,1000/scale));
            for(viewer.page=0;viewer.page<5;viewer.page++){
                viewer.prefs.Key=scale==1.25?"Alt+B":"Ctrl+Alt+Space";
                viewer.Render();
                surface.Measure(size);surface.Arrange(new Rect(size));surface.UpdateLayout();
                Require(viewer.heading.Text==Titles[viewer.page],"localized page");
                if(viewer.page==3 && language=="ru"){
                    var options=viewer.content.Children.OfType<Border>().Select(b=>b.Child).OfType<StackPanel>()
                        .SelectMany(s=>s.Children.OfType<CheckBox>());
                    Require(options.Single(b=>System.Windows.Automation.AutomationProperties.GetName(b)=="Шумоподавление").IsChecked==true,"noise setting");
                    var log=options.Single(b=>System.Windows.Automation.AutomationProperties.GetName(b)=="Вести журнал диктовки");
                    log.IsChecked=true;
                    Require(Preferences.Read().Diagnostics,"log checkbox on");
                    log.IsChecked=false;
                    Require(!Preferences.Read().Diagnostics,"log checkbox off");
                    var result=options.Single(b=>System.Windows.Automation.AutomationProperties.GetName(b)=="Показывать уведомление после диктовки");
                    Require(result.IsChecked==true,"notice checkbox default");
                    result.IsChecked=false;
                    Require(!Preferences.Read().ShowResultNotice,"notice checkbox off");
                    result.IsChecked=true;
                    Require(Preferences.Read().ShowResultNotice,"notice checkbox on");
                    viewer.Get<ScrollViewer>("Scroll").ScrollToTop();
                    surface.UpdateLayout();
                }
                Require(viewer.nav.Children.Count==5 && viewer.content.ActualWidth>400,"layout");
                var logo=viewer.Get<Image>("Logo");
                Require(logo.Source!=null && logo.ActualWidth>=64 && logo.ActualHeight>=64,"sidebar logo");
                if(viewer.page==2)Require(viewer.heading.Text==(language=="ru"?"Яз. пакеты":"Languages") &&
                    System.Windows.Automation.AutomationProperties.GetName(viewer.nav.Children[2])==viewer.heading.Text &&
                    Pack.All[0].Name.StartsWith(language=="ru"?"Русский":"Russian"),"package title");
                var bmp=new RenderTargetBitmap((int)(size.Width*scale),(int)(size.Height*scale),96*scale,96*scale,PixelFormats.Pbgra32);
                bmp.Render(surface);
                var png=new PngBitmapEncoder();png.Frames.Add(BitmapFrame.Create(bmp));
                using(var output=File.Create(Path.Combine(stage,(language=="ru"?"screen-":"en-screen-")+viewer.page+"-"+(int)(100*scale)+".png")))png.Save(output);
            }
        }
        }
        smallIcon.Dispose();viewer.db.Dispose();viewer.engine.Dispose();
        Console.WriteLine("OK: WPF render EN/RU x 5 views x 100/125/150%");
        foreach(var m in Pack.All)File.Delete(".local/"+m.FileName);
        File.Delete(".local/"+Pack.Vad);
        Directory.Delete(".local");
        foreach(var file in new[]{"invalid.gz","history.sqlite","settings.xml",Engine.LogName,Engine.LogName+".1"})File.Delete(file);
        Directory.SetCurrentDirectory(root);
        Directory.Delete(temp);
    }
}
