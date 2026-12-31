using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using Forms=System.Windows.Forms;

static class Ui {
    public static bool Known(string value){return value=="en" || value=="ru";}
    public static string Language {get{return russian?"ru":"en";}}
    public static CultureInfo Culture {get{return CultureInfo.GetCultureInfo(russian?"ru-RU":"en-US");}}
    static bool russian;
    public static void Set(string value){russian=value=="ru";}
    public static string T(string en,string ru){return russian?ru:en;}
}

partial class Vox {
    Forms.ToolStripItem openItem,exitItem;
    Window picker;

    void TranslateTray(){
        if(tray==null)return;
        tray.Text=Ui.T("Vox · Dictation","Vox · Диктовка");
        openItem.Text=Ui.T("Open Vox","Открыть Vox");
        clipboardItem.Text=Ui.T("Copy text","Скопировать текст");
        exitItem.Text=Ui.T("Quit Vox","Выйти из Vox");
    }

    bool SaveLanguage(string code){
        var next=prefs.Clone();
        next.InterfaceLanguage=code;
        try{next.Save();}
        catch(IOException){return false;}
        catch(UnauthorizedAccessException){return false;}
        prefs=next;
        Ui.Set(code);
        TranslateTray();
        if(engine!=null)engine.Command(code=="en"?"E":"U");
        return true;
    }

    void LanguageRow(){
        var selector=Choose(new System.Collections.Generic.List<string>{"English","Русский"},
            Ui.Language=="ru"?1:0,i=>{
                if(SaveLanguage(i==0?"en":"ru")){
                    feedback="";
                    devices=Input.Devices();
                }else Say(Ui.T("Could not save the language. Try again.","Не удалось сохранить язык. Повторите попытку."));
                Render();
            });
        System.Windows.Automation.AutomationProperties.SetAutomationId(selector,"InterfaceLanguage");
        selector.IsEnabled=!switching && !learning;
        content.Children.Add(Card(Row(Ui.T("Interface language","Язык интерфейса"),selector,
            Ui.T("Speech recognition language stays the same.","Язык распознавания останется прежним."))));
    }

    // Reuse the shell's dark theme, including its keyboard and mouse styles.
    static Window Dialog(StackPanel body,Window owner){
        var resources=Assembly.GetExecutingAssembly();
        Window dialog;
        using(var stream=resources.GetManifestResourceStream("Shell.xaml"))
            dialog=(Window)XamlReader.Load(stream);
        dialog.MinHeight=dialog.MinWidth=0;
        dialog.Width=448;
        dialog.SizeToContent=SizeToContent.Height;
        dialog.ResizeMode=ResizeMode.NoResize;
        dialog.Content=body;
        if(owner!=null){
            dialog.Owner=owner;dialog.WindowStartupLocation=WindowStartupLocation.CenterOwner;
            dialog.Icon=owner.Icon;
        }
        dialog.SourceInitialized+=delegate{
            int v=1;
            DwmSetWindowAttribute(new WindowInteropHelper(dialog).Handle,20,ref v,4);
        };
        return dialog;
    }

    static Grid Actions(Button left,Button right){
        var row=new Grid{Margin=new Thickness(0,24,0,0)};
        row.ColumnDefinitions.Add(new ColumnDefinition());
        row.ColumnDefinitions.Add(new ColumnDefinition());
        Grid.SetColumn(right,1);
        left.Margin=new Thickness(0,0,6,0);
        right.Margin=new Thickness(6,0,0,0);
        left.Height=right.Height=44;
        row.Children.Add(left);row.Children.Add(right);
        return row;
    }

    bool EnsureLanguage(){
        if(Ui.Known(prefs.InterfaceLanguage)) return true;
        if(picker!=null){picker.Activate();return false;}
        var body=new StackPanel{Margin=new Thickness(32,26,32,30)};
        var dialog=picker=Dialog(body,null);
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("vox.ico")){
            var icons=new IconBitmapDecoder(stream,BitmapCreateOptions.PreservePixelFormat,BitmapCacheOption.OnLoad);
            dialog.Icon=icons.Frames.OrderByDescending(frame=>frame.PixelWidth).First();
        }
        var brand=new StackPanel{Orientation=Orientation.Horizontal,HorizontalAlignment=HorizontalAlignment.Center,
            Margin=new Thickness(0,0,0,20)};
        brand.Children.Add(new Image{Source=dialog.Icon,Width=52,Height=52,Margin=new Thickness(0,0,10,0)});
        brand.Children.Add(Text("Vox",28,White,true));
        body.Children.Add(brand);
        foreach(var title in new[]{"Choose a display language","Выберите язык интерфейса"}){
            var line=Text(title,20,White,true);
            line.TextAlignment=TextAlignment.Center;
            line.Margin=new Thickness(0,2,0,2);
            body.Children.Add(line);
        }
        var error=Text("",13,"#FFBB99");
        error.TextAlignment=TextAlignment.Center;
        error.Visibility=Visibility.Collapsed;
        Action<string> choose=code=>{
            if(SaveLanguage(code)){dialog.DialogResult=true;return;}
            error.Text="Could not save. Try again.\nНе удалось сохранить. Повторите попытку.";
            error.Visibility=Visibility.Visible;
        };
        var en=Btn("English",()=>choose("en"),true);
        var ru=Btn("Русский",()=>choose("ru"));
        en.IsDefault=true;
        dialog.Loaded+=delegate{en.Focus();};
        dialog.PreviewKeyDown+=(s,e)=>{if(e.Key==Key.Escape)dialog.Close();};
        body.Children.Add(Actions(en,ru));
        body.Children.Add(error);
        try{return dialog.ShowDialog()==true;}
        finally{picker=null;}
    }
}
