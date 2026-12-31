using System;
using System.Linq;
using System.Collections.Generic;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Input;
using System.IO;
using System.Threading;
using System.Threading.Tasks;

partial class Vox {
    static Brush Paint(string hex){return (Brush)new BrushConverter().ConvertFromString(hex);}
    static TextBlock Text(string s,double size=14,string color="#E2EBE6",bool bold=false){
        return new TextBlock{Text=s,Foreground=Paint(color),FontSize=size,FontWeight=bold?FontWeights.SemiBold:FontWeights.Normal,
            VerticalAlignment=VerticalAlignment.Center,TextWrapping=TextWrapping.Wrap};
    }
    static Button Btn(string s,Action click,bool primary=false){
        var b=new Button{Content=s,VerticalAlignment=VerticalAlignment.Center,HorizontalContentAlignment=HorizontalAlignment.Center};
        if(primary){b.Background=Paint(Mint);b.Foreground=Paint("#082419");}
        b.Click+=delegate{click();};
        return b;
    }
    static DockPanel Row(string title,FrameworkElement right,string caption=null){
        var row=new DockPanel{Margin=new Thickness(0,4,0,4)};
        right.Margin=new Thickness(10,0,0,0);
        DockPanel.SetDock(right,Dock.Right);
        row.Children.Add(right);
        var titlePanel=new StackPanel{VerticalAlignment=VerticalAlignment.Center};
        titlePanel.Children.Add(Text(title,14,White,true));
        if(caption!=null){
            var note=Text(caption,12,Dim);note.Margin=new Thickness(0,3,0,0);titlePanel.Children.Add(note);
        }
        row.Children.Add(titlePanel);
        return row;
    }
    static Border Card(params UIElement[] items){
        var stack=new StackPanel();
        foreach(var item in items) stack.Children.Add(item);
        return new Border{Child=stack,Background=Paint("#131A17"),CornerRadius=new CornerRadius(13),
            BorderThickness=new Thickness(1),BorderBrush=Paint("#26342C"),Padding=new Thickness(17,9,17,9),Margin=new Thickness(0,0,0,10)};
    }
    static Border Rule(){return new Border{Height=1,Background=Paint("#29352F"),Margin=new Thickness(0,4,0,4)};}
    void Label(string s){
        var text=Text(s.ToUpperInvariant(),11,Dim,true);
        text.Margin=new Thickness(2,9,0,7);content.Children.Add(text);
    }
    void Navigate(int i){
        if(page==3) EndCheck();
        learning=false;
        if(i==3)devices=Input.Devices();
        page=i;
        feedback="";
        Get<ScrollViewer>("Scroll").ScrollToTop();
        Render();
    }
    void Render(){
        if(win==null)return;
        var titles=Titles;
        Get<Button>("Exit").Content=Ui.T("Quit Vox","Выйти из Vox");
        nav.Children.Clear();content.Children.Clear();heading.Text=titles[page];
        foreach(int i in new[]{0,1,2,4,3}){
            int target=i;
            var button=Btn("",()=>Navigate(target));
            var items=new StackPanel{Orientation=Orientation.Horizontal};
            var color=i==page?Mint:"#C1CEC6";
            var symbol=Text(Symbols[i],17,color);
            symbol.FontFamily=new FontFamily("Segoe MDL2 Assets");
            symbol.Margin=new Thickness(0,0,10,0);
            items.Children.Add(symbol);items.Children.Add(Text(titles[i],14,color,i==page));
            System.Windows.Automation.AutomationProperties.SetName(button,titles[i]);
            button.HorizontalContentAlignment=HorizontalAlignment.Left;
            button.Padding=new Thickness(11,12,0,12);
            button.Background=Paint(i==page?"#18392C":"Transparent");
            button.Content=items;button.Margin=new Thickness(0,2,0,2);
            nav.Children.Add(button);
        }
        if(page==0) Home();
        if(page==1) History();
        if(page==2) Models();
        if(page==3) Settings();
        if(page==4) Processing();
        Footer();
    }
    void Home(){
        if(!Active.Installed){
            content.Children.Add(Card(Row(Ui.T("Install a language pack","Установите язык"),Btn(Ui.T("View packs","К пакетам"),()=>Navigate(2),true),Ui.T("You need a language pack to start dictating.","Для первого запуска нужен языковой пакет."))));
            return;
        }
        var keycaps=new WrapPanel{HorizontalAlignment=HorizontalAlignment.Center,Margin=new Thickness(0,15,0,14)};
        foreach(var key in prefs.Key.Split('+')){
            if(keycaps.Children.Count>0) keycaps.Children.Add(Text("+",16,Dim));
            keycaps.Children.Add(new Border{Background=Paint("#1D392F"),BorderBrush=Paint("#36644F"),BorderThickness=new Thickness(1,1,1,3),
                CornerRadius=new CornerRadius(9),Margin=new Thickness(7,0,7,0),Padding=new Thickness(15,9,15,9),Child=Text(key,17,Mint,true)});
        }
        var title=Text(engine.Busy?Ui.T("Dictating","Идёт диктовка"):prefs.Hold?Ui.T("Hold to dictate","Удерживайте для диктовки"):Ui.T("Press to dictate","Нажмите для диктовки"),18,White,true);
        title.HorizontalAlignment=HorizontalAlignment.Center;title.Margin=new Thickness(0,12,0,0);
        var hint=Text(prefs.Hold?Ui.T("Release any key in the shortcut to stop. Esc to cancel.","Для остановки отпустите любую клавишу сочетания. Esc отменит запись."):Ui.T("Press again to stop. Esc to cancel.","Повторное нажатие завершит запись. Esc отменит её."),13,Dim);
        hint.TextAlignment=TextAlignment.Center;hint.Margin=new Thickness(0,0,0,12);
        var hero=Card(title,keycaps,hint);
        hero.Background=new LinearGradientBrush(Color.FromRgb(19,36,29),Color.FromRgb(17,24,21),90);
        content.Children.Add(hero);
        if(problem!="") content.Children.Add(Card(Row(problem,Btn(Ui.T("Try again","Повторить"),()=>Apply(prefs)))));
        Label(Ui.T("Speech recognition","Распознавание"));
        content.Children.Add(Card(Row(Ui.T("Language","Язык"),Languages()),Rule(),
            Row(Ui.T("Microphone","Микрофон"),Btn(Ui.T("Configure","Настроить"),()=>Navigate(3)),DeviceName())));
        Label(Ui.T("Last dictation","Последняя диктовка"));
        var value=last;
        if(value.Length==0 && prefs.History){
            var recent=db.Search("").FirstOrDefault();if(recent!=null)value=recent.Text;
        }
        if(value.Length==0) content.Children.Add(Card(Row(Ui.T("Your text will appear here","Здесь появится текст"),Btn(Ui.T("History","История"),()=>Navigate(1)),
            Ui.T("Place the cursor in a text field and start dictating.","Установите курсор в поле и начните диктовку."))));
        else content.Children.Add(Card(Text(value,15),Rule(),Row(Ui.T("Result","Результат"),Btn(Ui.T("Copy","Скопировать"),()=>Copy(value)))));
    }

    ComboBox Choose(List<string> names,int selected,Action<int> onChange){
        var box=new ComboBox{Width=202,ItemsSource=names,SelectedIndex=selected,VerticalAlignment=VerticalAlignment.Center};
        box.SelectionChanged+=delegate{if(box.SelectedIndex>=0)onChange(box.SelectedIndex);};
        return box;
    }
    ComboBox Languages(){
        var names=Pack.Names;
        var codes=names.Keys.Where(c=>Pack.All.Any(p=>p.Installed && p.Codes.Contains(c))).ToList();
        var box=Choose(codes.Select(c=>names[c]).ToList(),codes.IndexOf(prefs.Language),i=>{
            var next=prefs.Clone();next.Language=codes[i];
            if(!Active.Installed || !Active.Codes.Contains(next.Language))
                next.Pack=Pack.All.First(x=>x.Installed&&x.Codes.Contains(next.Language)).Id;
            Apply(next);
        });
        box.IsEnabled=!switching && !engine.Busy;
        return box;
    }
    ProgressBar downloadBar;
    TextBlock downloadLabel;
    void Models(){
        content.Children.Add(Text(Ui.T("Choose a pack for offline speech recognition. One download covers all languages in a pack.","Выберите пакет для локального распознавания. Для языков внутри одного пакета достаточно одной загрузки."),14,Dim));
        if(Active.Installed) {
            Label(Ui.T("Active language","Активный язык"));content.Children.Add(Card(Row(Ui.T("Recognize speech in","Распознавать на языке"),Languages())));
        }
        Label(Ui.T("TinyASR packs","Пакеты TinyASR"));
        foreach(var pack in Pack.All){
            var p=pack;
            string info=String.Format(Ui.Culture,Ui.T("{0:0.0} MB   ·   {1}","{0:0.0} МБ   ·   {1}"),(p.Bytes+1936861)/1048576.0,p.Id.ToUpperInvariant());
            if(downloading==p){
                content.Children.Add(Card(Row(p.Name,Btn(Ui.T("Cancel","Отменить"),()=>cancel.Cancel()),info),
                    downloadBar=Progress(percent),downloadLabel=Text(Ui.T("Downloading and verifying  ","Загрузка и проверка  ")+percent+"%",12,Mint)));
            } else if(p.Installed){
                bool active=p.Id==prefs.Pack;
                var actions=new WrapPanel{Margin=new Thickness(0,9,0,1)};
                if(!active){
                    var select=Btn(Ui.T("Select","Выбрать"),()=>Select(p),true);select.Margin=new Thickness(0,0,7,0);actions.Children.Add(select);
                }
                if(active && problem!="" && downloading==null){
                    var repair=Btn(Ui.T("Reinstall","Переустановить"),()=>Download(p));repair.Margin=new Thickness(0,0,7,0);actions.Children.Add(repair);
                }
                var remove=Btn(Ui.T("Remove","Удалить"),()=>Remove(p));remove.IsEnabled=!switching && !engine.Busy && downloading==null;
                actions.Children.Add(remove);
                content.Children.Add(Card(Row(p.Name,Text(active?Ui.T("Active","Активен"):Ui.T("Installed","Установлен"),12,Mint,true),info),actions));
            } else {
                var download=Btn(p.Bundled?Ui.T("Install","Установить"):Ui.T("Download","Скачать"),()=>Download(p),downloading==null);
                download.IsEnabled=downloading==null;
                content.Children.Add(Card(Row(p.Name,download,info)));
            }
        }
    }
    void Select(Pack pack){
        var next=prefs.Clone();next.Pack=pack.Id;
        if(!pack.Codes.Contains(next.Language)) next.Language=pack.Codes[0];
        Apply(next);
    }
    bool Confirm(string question){
        var body=new StackPanel{Margin=new Thickness(28)};
        var dialog=Dialog(body,win);
        body.Children.Add(Text(question,16,White,true));
        var no=Btn(Ui.T("Cancel","Отмена"),()=>dialog.DialogResult=false);
        no.IsDefault=no.IsCancel=true;
        body.Children.Add(Actions(no,Btn(Ui.T("Delete","Удалить"),()=>dialog.DialogResult=true)));
        return dialog.ShowDialog()==true;
    }
    void Remove(Pack p){
        if(engine.Busy || switching || !Confirm(Ui.T("Remove the ","Удалить ")+(p==Active?Ui.T("active ","активный "):"")+Ui.T("language pack ","пакет ")+p.Name+"?"))return;
        if(p==Active) engine.Dispose();
        File.Delete(".local/"+p.FileName);
        if(p==Active){
            var other=Pack.All.FirstOrDefault(x=>x.Installed);
            if(other!=null) Select(other);
            else {problemText=null;feedback="";File.Delete(".local/"+Pack.Vad);}
        }
        Render();
    }
    async void Download(Pack p){
        if(downloading!=null) return;
        downloading=p;cancel=new CancellationTokenSource();percent=0;feedback="";
        Render();
        var progress=new Progress<int>(n=>{
            if(downloading!=p || n==percent)return;
            percent=n;
            if(page==2) ModelsProgress(n);
        });
        bool activate=!Active.Installed || Active==p;
        try {
            await Task.Run(()=>p.Install(cancel.Token,progress));
            Say(Ui.T("Language pack installed","Пакет установлен"));
            if(activate && !closeAfterDownload)Select(p);
        }catch(Exception ex){
            if(profile.EndsWith("Vox-QA"))File.WriteAllText("transfer.txt",ex.ToString());
            Say(cancel.IsCancellationRequested?Ui.T("Download cancelled","Загрузка отменена"):Ui.T("Could not install the pack. Check your connection and try again.","Не удалось установить пакет. Проверьте сеть и повторите загрузку."));}
        finally {
            downloading=null;cancel.Dispose();cancel=null;
            if(closeAfterDownload)Exit();else Render();
        }
    }
    void ModelsProgress(int n){
        if(downloadBar!=null){downloadBar.Value=n;downloadLabel.Text=Ui.T("Downloading and verifying  ","Загрузка и проверка  ")+n+"%";}
    }
    StackPanel historyList;
    int limit=30;
    void History(){
        var box=new TextBox{Text=search,ToolTip=Ui.T("Search text","Поиск по тексту"),VerticalContentAlignment=VerticalAlignment.Center};
        var clear=Btn(Ui.T("Clear","Очистить"),()=>{
            if(Confirm(Ui.T("Delete all dictations from history?","Удалить все диктовки из истории?"))){
                db.Clear();last="";clipboardItem.Enabled=false;RefreshHistory();
            }
        });
        DockPanel.SetDock(clear,Dock.Right);clear.Margin=new Thickness(10,0,0,0);
        var line=new DockPanel();line.Children.Add(clear);line.Children.Add(box);
        Label(Ui.T("Search text","Поиск по тексту"));content.Children.Add(line);
        box.TextChanged+=delegate{search=box.Text;limit=30;RefreshHistory();};
        historyList=new StackPanel{Margin=new Thickness(0,16,0,0)};
        content.Children.Add(historyList);RefreshHistory();
    }
    void RefreshHistory(){
        if(historyList==null || page!=1)return;
        historyList.Children.Clear();
        var entries=db.Search(search).Take(limit+1).ToList();
        if(entries.Count==0)historyList.Children.Add(Text(search!=""?Ui.T("No matches","Совпадений нет"):prefs.History?Ui.T("No dictations yet","Диктовок пока нет"):Ui.T("History is off","Сохранение истории выключено"),14,Dim));
        foreach(var entry in entries.Take(limit)){
            var item=entry;
            var actions=new StackPanel{Orientation=Orientation.Horizontal};
            actions.Children.Add(Btn(Ui.T("Copy","Копировать"),()=>Copy(item.Text)));
            var del=Btn("\uE74D",()=>{
                db.Delete(item.Id);
                if(last==item.Text){last="";clipboardItem.Enabled=false;}
                RefreshHistory();
            });
            del.FontFamily=new FontFamily("Segoe MDL2 Assets");del.ToolTip=Ui.T("Remove","Удалить");
            del.Margin=new Thickness(6,0,0,0);actions.Children.Add(del);
            string meta=item.When.ToString(Ui.T("MMM d, yyyy  HH:mm","dd.MM.yyyy  HH:mm"),Ui.Culture)+"   ·   "+item.Language.ToUpperInvariant()+"   ·   "+(item.Duration/1000.0).ToString("0.0",Ui.Culture)+Ui.T(" s"," с");
            if(item.Original==null)historyList.Children.Add(Card(Row(meta,actions),Text(item.Text,15)));
            else historyList.Children.Add(Card(Row(meta,actions),Text(item.Text,15),Rule(),
                Row(Ui.T("Original","Оригинал"),Btn(Ui.T("Copy original","Копировать оригинал"),()=>Copy(item.Original))),Text(item.Original,14,Dim)));
        }
        if(entries.Count>limit)historyList.Children.Add(Btn(Ui.T("Show more","Показать ещё"),()=>{limit+=30;RefreshHistory();}));
    }
}
