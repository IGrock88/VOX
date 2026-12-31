using System;
using System.Diagnostics;
using System.Linq;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

partial class Vox {
    StartupSetting startupSetting;
    static CheckBox Option(string label,bool? state){
        var check=new CheckBox{
            Content=Text(label,14,White,true),
            IsChecked=state,IsEnabled=state.HasValue,VerticalContentAlignment=VerticalAlignment.Center,
            Padding=new Thickness(8,0,0,0),Margin=new Thickness(0,4,0,4)
        };
        System.Windows.Automation.AutomationProperties.SetName(check,label);
        return check;
    }
    void StartupRow(){
        var state=startupSetting.State();
        var check=Option("Запускать при входе в Windows",state);
        bool restoring=false;
        RoutedEventHandler changed=delegate{
            if(restoring)return;
            var requested=check.IsChecked;
            var actual=startupSetting.State(requested);
            if(actual!=requested){
                restoring=true;
                check.IsChecked=startupSetting.State();
                restoring=false;
                Say("Не удалось изменить автозапуск. Проверьте права доступа и путь к Vox.");
            } else Say(actual==true?"Автозапуск включён":"Автозапуск выключен");
        };
        check.Checked+=changed;
        check.Unchecked+=changed;
        var notify=Option("Показывать уведомление после диктовки",prefs.ShowResultNotice);
        notify.IsEnabled=!switching;
        RoutedEventHandler saveNotice=delegate{
            prefs.ShowResultNotice=notify.IsChecked==true;
            prefs.Save();
        };
        notify.Checked+=saveNotice;
        notify.Unchecked+=saveNotice;
        content.Children.Add(Card(check,Text(state.HasValue
            ?"Vox откроется в трее без заставки. Микрофон останется выключенным."
            :"Windows не разрешила проверить автозапуск.",12,Dim),Rule(),notify,
            Text("На 2 секунды показать, где найти распознанный текст.",12,Dim)));
    }
    Process meter;
    ProgressBar level;
    TextBlock levelText;
    string sample="";
    Button testButton;
    TextBox output;
    bool testing;

    static ProgressBar Progress(int percent){
        return new ProgressBar{Height=7,Value=percent,Maximum=100,Foreground=Paint(Mint),Background=Paint("#26372F"),
            BorderThickness=new Thickness(0),Margin=new Thickness(0,9,0,8)};
    }
    string DeviceName(){
        var current=devices.FirstOrDefault(x=>x.Id==prefs.Device);
        return current==null?"Устройство недоступно":current.Name;
    }
    void Settings(){
        Label("Приложение");
        StartupRow();
        Label("Устройство ввода");
        var box=new ComboBox{ToolTip=DeviceName(),MaxDropDownHeight=276,Margin=new Thickness(0,4,0,0)};
        foreach(var device in devices){
            box.Items.Add(new ComboBoxItem{Content=device.Name+(device.Enabled?"":"  ·  Недоступно"),
                IsEnabled=device.Enabled,Opacity=device.Enabled?1:0.5});
        }
        box.SelectedIndex=devices.FindIndex(x=>x.Id==prefs.Device);
        if(box.SelectedIndex<0){
            box.Items.Add(new ComboBoxItem{Content="Выбранный микрофон недоступен",IsEnabled=false});
            box.SelectedIndex=devices.Count;
        }
        box.IsEnabled=!engine.Busy && !switching && !learning;
        box.SelectionChanged+=delegate{
            if(box.SelectedIndex<0 || box.SelectedIndex>=devices.Count)return;
            StopMeter();
            var next=prefs.Clone();next.Device=devices[box.SelectedIndex].Id;
            Apply(next,true);
        };
        var refresh=Btn("\uE72C",()=>{devices=Input.Devices();Render();});
        refresh.FontFamily=new FontFamily("Segoe MDL2 Assets");refresh.ToolTip="Обновить устройства";
        var picker=new DockPanel();DockPanel.SetDock(refresh,Dock.Right);refresh.Margin=new Thickness(7,4,0,0);
        picker.Children.Add(refresh);picker.Children.Add(box);
        level=Progress(0);
        levelText=Text(meter==null?"Уровень микрофона":"Микрофон включён · 10 с",12,Dim);
        var check=Btn(meter==null?"Проверить уровень":"Остановить",()=>{
            if(meter==null) StartMeter(); else {StopMeter();Render();}
        });
        check.FontSize=12;check.Padding=new Thickness(10,5,10,5);
        check.IsEnabled=!engine.Busy && !switching;
        DockPanel.SetDock(check,Dock.Right);
        var bar=new DockPanel();
        bar.Children.Add(check);bar.Children.Add(levelText);
        var denoise=Option("Шумоподавление",prefs.Denoise);
        denoise.IsEnabled=box.IsEnabled;
        denoise.Click+=delegate{
            if(engine.Busy || switching){denoise.IsChecked=prefs.Denoise;return;}
            StopMeter();
            var next=prefs.Clone();
            next.Denoise=denoise.IsChecked==true;
            Apply(next);
        };
        content.Children.Add(Card(picker,level,bar,Rule(),denoise,
            Text("Ослабляет низкочастотный гул при диктовке и в тесте.",12,Dim)));
        Label("Тест распознавания");
        testButton=Btn(testing?"Остановить":"Тест",()=>{
            StopMeter();
            if(!testing) {sample="";output.Text="";}
            engine.Command("T");
        },true);
        testButton.IsEnabled=engine.Ready && !switching && !learning && (!engine.Busy || testing);
        output=new TextBox{IsReadOnly=true,Text=sample,MinHeight=64,MaxHeight=120,TextWrapping=TextWrapping.Wrap,
            VerticalScrollBarVisibility=ScrollBarVisibility.Auto,Margin=new Thickness(0,6,0,4)};
        content.Children.Add(Card(Row(engine.Ready?"Проверочная фраза":"Сначала установите пакет",testButton,
            "Нажмите ещё раз для расшифровки. Тест не сохраняется."),output));
        Label("Управление");
        var record=Btn(learning?"Нажмите клавиши…":prefs.Key,()=>{
            StopMeter();engine.Command("P");learning=true;Render();Say("Нажмите сочетание. Esc — отмена");
        });
        record.IsEnabled=!switching && !engine.Busy;
        var mode=Choose(new[]{"По нажатию","Удержание"}.ToList(),prefs.Hold?1:0,i=>{
            var next=prefs.Clone();next.Hold=i==1;Apply(next);
        });
        mode.IsEnabled=!switching && !engine.Busy && !learning;
        var hint=prefs.Key.StartsWith("Alt+",StringComparison.Ordinal) && prefs.Key.LastIndexOf('+')==3
            ?"Если поле теряет фокус из-за Alt, попробуйте Ctrl+Alt+Space.":null;
        content.Children.Add(Card(Row("Горячая клавиша",record,hint),Rule(),Row("Режим записи",mode,
            prefs.Hold?"Для остановки отпустите любую клавишу сочетания":"Нажмите ещё раз для остановки")));
        var pauses=new[]{0,1000,1500,2000,3000,5000};
        var pause=Choose(new[]{"Выключена","1 секунда","1,5 секунды","2 секунды","3 секунды","5 секунд"}.ToList(),
            Math.Max(0,Array.IndexOf(pauses,prefs.PauseMs)),i=>{
                var next=prefs.Clone();next.PauseMs=pauses[i];Apply(next);
            });
        pause.IsEnabled=mode.IsEnabled && !prefs.Hold;
        content.Children.Add(Card(Row("Остановка по тишине",pause,prefs.Hold?
            "Доступна в режиме «По нажатию».":"После начала речи запись завершится при паузе. Лимит — 10 минут.")));
        Label("Производительность");
        var minutes=new[]{0,1,2,5,15,30};
        var unload=Choose(new[]{"Никогда","Через 1 минуту","Через 2 минуты","Через 5 минут","Через 15 минут","Через 30 минут"}.ToList(),
            Math.Max(0,Array.IndexOf(minutes,prefs.UnloadMinutes)),i=>{
                var next=prefs.Clone();next.UnloadMinutes=minutes[i];Apply(next);
            });
        unload.IsEnabled=mode.IsEnabled;
        content.Children.Add(Card(Row("Выгружать TinyASR при простое",unload,
            "Освобождает память. После паузы запись начнётся сразу, а первый результат может появиться чуть позже.")));
        Label("Диагностика");
        var logging=Option("Вести журнал диктовки",prefs.Diagnostics);
        logging.IsEnabled=!switching;
        RoutedEventHandler changeLog=delegate{
            prefs.Diagnostics=logging.IsChecked==true;
            prefs.Save();
            engine.EnableDiagnostics(prefs.Diagnostics);
            Say(prefs.Diagnostics?"Журнал включён":"Журнал выключен");
        };
        logging.Checked+=changeLog;
        logging.Unchecked+=changeLog;
        var openLog=Btn("Открыть журнал",()=>{
            var path=System.IO.Path.GetFullPath(Engine.LogName);
            if(!System.IO.File.Exists(path)){Say("Журнал ещё пуст. Включите его и начните диктовку.");return;}
            try{Process.Start(System.IO.Path.Combine(Environment.SystemDirectory,"notepad.exe"),"\""+path+"\"");}
            catch(System.ComponentModel.Win32Exception){Say("Журнал доступен в папке %LOCALAPPDATA%\\Vox.");}
        });
        content.Children.Add(Card(logging,Row("События и время",openLog,
            "Отпускание клавиши, запись и распознавание. Без аудио и текста диктовок.")));
        Label("Вывод");
        var method=Choose(new[]{"Буфер обмена (авто)","Эмуляция клавиатуры"}.ToList(),prefs.KeyboardInput?1:0,i=>{
            var next=prefs.Clone();next.KeyboardInput=i==1;Apply(next);
        });
        var clipboard=Choose(new[]{"Восстанавливать","Оставлять диктовку"}.ToList(),prefs.KeepDictation?1:0,i=>{
            var next=prefs.Clone();next.KeepDictation=i==1;Apply(next);
        });
        method.IsEnabled=!switching && !engine.Busy && !learning;
        clipboard.IsEnabled=method.IsEnabled && !prefs.KeyboardInput;
        content.Children.Add(Card(Row("Метод вставки",method,prefs.KeyboardInput?
            "Ввод без буфера обмена.":"Vox выберет команду вставки по полю ввода."),Rule(),
            Row("После вставки",clipboard,prefs.KeyboardInput?"Буфер не используется.":
                prefs.KeepDictation?"В буфере останется текст диктовки.":"Vox вернёт прежнее содержимое буфера.")));
        Label("История");
        var keep=Btn(prefs.History?"Включено":"Выключено",()=>{
            prefs.History=!prefs.History;prefs.Save();Render();
        },prefs.History);
        var days=new[]{1,7,30,90,0};
        var retention=Choose(new[]{"1 день","7 дней","30 дней","90 дней","Бессрочно"}.ToList(),Array.IndexOf(days,prefs.Days),i=>{
            if(days[i]!=0 && (prefs.Days==0 || days[i]<prefs.Days) &&
                !Confirm("Удалить записи старше нового срока?")){Render();return;}
            prefs.Days=days[i];prefs.Save();db.Prune(prefs.Days);
        });
        content.Children.Add(Card(Row("Сохранять диктовки",keep,"На этом компьютере, без аудио"),Rule(),Row("Срок хранения",retention)));
    }
    void EndCheck(){
        StopMeter();
        if(learning){engine.Command("R");learning=false;}
        engine.Command("X");
        testing=false;
    }
    void ShowLevel(string raw){
        int peak;
        if(page==3 && level!=null && int.TryParse(raw,out peak))
            level.Value=Math.Max(0,Math.Min(100,100+40*Math.Log10(Math.Max(1,peak)/32768.0)));
    }
    async void StartMeter(){
        if(meter!=null || engine.Busy || page!=3 || win==null || !win.IsVisible)return;
        var info=Pack.ProcessInfo("--meter",".");
        info.RedirectStandardInput=true;
        info.EnvironmentVariables["VOX_INPUT_ID"]=prefs.Device;
        var p=meter=Process.Start(info);
        Render();
        try {
            string line;
            while(meter==p && (line=await p.StandardOutput.ReadLineAsync())!=null)
                if(meter==p)ShowLevel(line);
            if(meter==p){
                p.WaitForExit();
                if(p.ExitCode!=0)Say("Нет сигнала. Проверьте устройство и доступ к микрофону.");
            }
        }catch(System.IO.IOException){}
        finally {
            if(meter==p){meter=null;if(page==3 && !quitting)Render();}
            p.Dispose();
        }
    }
    void StopMeter(){
        var p=meter;meter=null;
        if(p==null)return;
        try{if(!p.HasExited){p.StandardInput.Write("X");p.StandardInput.Flush();if(!p.WaitForExit(200))p.Kill();}}
        catch(System.IO.IOException){}
        if(level!=null) level.Value=0;
    }
}
