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
        var check=Option(Ui.T("Start Vox when I sign in to Windows","Запускать при входе в Windows"),state);
        bool restoring=false;
        RoutedEventHandler changed=delegate{
            if(restoring)return;
            var requested=check.IsChecked;
            var actual=startupSetting.State(requested);
            if(actual!=requested){
                restoring=true;
                check.IsChecked=startupSetting.State();
                restoring=false;
                Say(Ui.T("Could not change startup settings. Check permissions and the path to Vox.","Не удалось изменить автозапуск. Проверьте права доступа и путь к Vox."));
            } else Say(actual==true?Ui.T("Launch at sign-in enabled","Автозапуск включён"):Ui.T("Launch at sign-in disabled","Автозапуск выключен"));
        };
        check.Checked+=changed;
        check.Unchecked+=changed;
        var notify=Option(Ui.T("Show a notification after dictation","Показывать уведомление после диктовки"),prefs.ShowResultNotice);
        notify.IsEnabled=!switching;
        RoutedEventHandler saveNotice=delegate{
            prefs.ShowResultNotice=notify.IsChecked==true;
            prefs.Save();
        };
        notify.Checked+=saveNotice;
        notify.Unchecked+=saveNotice;
        content.Children.Add(Card(check,Text(state.HasValue
            ?Ui.T("Vox starts in the tray without a splash screen. The microphone stays off.","Vox откроется в трее без заставки. Микрофон останется выключенным.")
            :Ui.T("Windows blocked access to startup settings.","Windows не разрешила проверить автозапуск."),12,Dim),Rule(),notify,
            Text(Ui.T("Show where to find your text for two seconds.","На 2 секунды показать, где найти распознанный текст."),12,Dim)));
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
        return current==null?Ui.T("Device unavailable","Устройство недоступно"):current.Name;
    }
    void Settings(){
        Label(Ui.T("Application","Приложение"));
        LanguageRow();
        StartupRow();
        Label(Ui.T("Input device","Устройство ввода"));
        var box=new ComboBox{ToolTip=DeviceName(),MaxDropDownHeight=276,Margin=new Thickness(0,4,0,0)};
        foreach(var device in devices){
            box.Items.Add(new ComboBoxItem{Content=device.Name+(device.Enabled?"":Ui.T("  ·  Unavailable","  ·  Недоступно")),
                IsEnabled=device.Enabled,Opacity=device.Enabled?1:0.5});
        }
        box.SelectedIndex=devices.FindIndex(x=>x.Id==prefs.Device);
        if(box.SelectedIndex<0){
            box.Items.Add(new ComboBoxItem{Content=Ui.T("Selected microphone unavailable","Выбранный микрофон недоступен"),IsEnabled=false});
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
        refresh.FontFamily=new FontFamily("Segoe MDL2 Assets");refresh.ToolTip=Ui.T("Refresh devices","Обновить устройства");
        var picker=new DockPanel();DockPanel.SetDock(refresh,Dock.Right);refresh.Margin=new Thickness(7,4,0,0);
        picker.Children.Add(refresh);picker.Children.Add(box);
        level=Progress(0);
        levelText=Text(meter==null?Ui.T("Microphone level","Уровень микрофона"):Ui.T("Microphone on · 10 s","Микрофон включён · 10 с"),12,Dim);
        var check=Btn(meter==null?Ui.T("Check level","Проверить уровень"):Ui.T("Stop","Остановить"),()=>{
            if(meter==null) StartMeter(); else {StopMeter();Render();}
        });
        check.FontSize=12;check.Padding=new Thickness(10,5,10,5);
        check.IsEnabled=!engine.Busy && !switching;
        DockPanel.SetDock(check,Dock.Right);
        var bar=new DockPanel();
        bar.Children.Add(check);bar.Children.Add(levelText);
        var denoise=Option(Ui.T("Noise reduction","Шумоподавление"),prefs.Denoise);
        denoise.IsEnabled=box.IsEnabled;
        denoise.Click+=delegate{
            if(engine.Busy || switching){denoise.IsChecked=prefs.Denoise;return;}
            StopMeter();
            var next=prefs.Clone();
            next.Denoise=denoise.IsChecked==true;
            Apply(next);
        };
        content.Children.Add(Card(picker,level,bar,Rule(),denoise,
            Text(Ui.T("Reduces low-frequency hum during dictation and tests.","Ослабляет низкочастотный гул при диктовке и в тесте."),12,Dim)));
        Label(Ui.T("Test transcription","Тест распознавания"));
        testButton=Btn(testing?Ui.T("Stop","Остановить"):Ui.T("Test","Тест"),()=>{
            StopMeter();
            if(!testing) {sample="";output.Text="";}
            engine.Command("T");
        },true);
        testButton.IsEnabled=engine.Ready && !switching && !learning && (!engine.Busy || testing);
        output=new TextBox{IsReadOnly=true,Text=sample,MinHeight=64,MaxHeight=120,TextWrapping=TextWrapping.Wrap,
            VerticalScrollBarVisibility=ScrollBarVisibility.Auto,Margin=new Thickness(0,6,0,4)};
        content.Children.Add(Card(Row(engine.Ready?Ui.T("Test phrase","Проверочная фраза"):Ui.T("Install a pack first","Сначала установите пакет"),testButton,
            Ui.T("Press again to transcribe. Test recordings are not saved.","Нажмите ещё раз для расшифровки. Тест не сохраняется.")),output));
        Label(Ui.T("Controls","Управление"));
        var record=Btn(learning?Ui.T("Press keys…","Нажмите клавиши…"):prefs.Key,()=>{
            StopMeter();engine.Command("P");learning=true;Render();Say(Ui.T("Press a shortcut. Esc to cancel","Нажмите сочетание. Esc — отмена"));
        });
        record.IsEnabled=!switching && !engine.Busy;
        var mode=Choose(new[]{Ui.T("Toggle","По нажатию"),Ui.T("Hold","Удержание")}.ToList(),prefs.Hold?1:0,i=>{
            var next=prefs.Clone();next.Hold=i==1;Apply(next);
        });
        mode.IsEnabled=!switching && !engine.Busy && !learning;
        var hint=prefs.Key.StartsWith("Alt+",StringComparison.Ordinal) && prefs.Key.LastIndexOf('+')==3
            ?Ui.T("If Alt causes the field to lose focus, try Ctrl+Alt+Space.","Если поле теряет фокус из-за Alt, попробуйте Ctrl+Alt+Space."):null;
        content.Children.Add(Card(Row(Ui.T("Keyboard shortcut","Горячая клавиша"),record,hint),Rule(),Row(Ui.T("Recording mode","Режим записи"),mode,
            prefs.Hold?Ui.T("Release any key in the shortcut to stop","Для остановки отпустите любую клавишу сочетания"):Ui.T("Press again to stop","Нажмите ещё раз для остановки"))));
        var pauses=new[]{0,1000,1500,2000,3000,5000};
        var pause=Choose(new[]{Ui.T("Off","Выключена"),Ui.T("1 second","1 секунда"),Ui.T("1.5 seconds","1,5 секунды"),Ui.T("2 seconds","2 секунды"),Ui.T("3 seconds","3 секунды"),Ui.T("5 seconds","5 секунд")}.ToList(),
            Math.Max(0,Array.IndexOf(pauses,prefs.PauseMs)),i=>{
                var next=prefs.Clone();next.PauseMs=pauses[i];Apply(next);
            });
        pause.IsEnabled=mode.IsEnabled && !prefs.Hold;
        content.Children.Add(Card(Row(Ui.T("Stop on silence","Остановка по тишине"),pause,prefs.Hold?
            Ui.T("Available in Toggle mode.","Доступна в режиме «По нажатию»."):Ui.T("Stop after a pause in speech. Maximum recording time is 10 minutes.","После начала речи запись завершится при паузе. Лимит — 10 минут."))));
        Label(Ui.T("Performance","Производительность"));
        var minutes=new[]{0,1,2,5,15,30};
        var unload=Choose(new[]{Ui.T("Never","Никогда"),Ui.T("After 1 minute","Через 1 минуту"),Ui.T("After 2 minutes","Через 2 минуты"),Ui.T("After 5 minutes","Через 5 минут"),Ui.T("After 15 minutes","Через 15 минут"),Ui.T("After 30 minutes","Через 30 минут")}.ToList(),
            Math.Max(0,Array.IndexOf(minutes,prefs.UnloadMinutes)),i=>{
                var next=prefs.Clone();next.UnloadMinutes=minutes[i];Apply(next);
            });
        unload.IsEnabled=mode.IsEnabled;
        content.Children.Add(Card(Row(Ui.T("Unload TinyASR when idle","Выгружать TinyASR при простое"),unload,
            Ui.T("Frees memory. Recording starts immediately, but the first result may take a little longer.","Освобождает память. После паузы запись начнётся сразу, а первый результат может появиться чуть позже."))));
        Label(Ui.T("Diagnostics","Диагностика"));
        var logging=Option(Ui.T("Log dictation events","Вести журнал диктовки"),prefs.Diagnostics);
        logging.IsEnabled=!switching;
        RoutedEventHandler changeLog=delegate{
            prefs.Diagnostics=logging.IsChecked==true;
            prefs.Save();
            engine.EnableDiagnostics(prefs.Diagnostics);
            Say(prefs.Diagnostics?Ui.T("Logging enabled","Журнал включён"):Ui.T("Logging disabled","Журнал выключен"));
        };
        logging.Checked+=changeLog;
        logging.Unchecked+=changeLog;
        var openLog=Btn(Ui.T("Open log","Открыть журнал"),()=>{
            var path=System.IO.Path.GetFullPath(Engine.LogName);
            if(!System.IO.File.Exists(path)){Say(Ui.T("The log is empty. Enable logging and start dictating.","Журнал ещё пуст. Включите его и начните диктовку."));return;}
            try{Process.Start(System.IO.Path.Combine(Environment.SystemDirectory,"notepad.exe"),"\""+path+"\"");}
            catch(System.ComponentModel.Win32Exception){Say(Ui.T("Find the log in %LOCALAPPDATA%\\Vox.","Журнал доступен в папке %LOCALAPPDATA%\\Vox."));}
        });
        content.Children.Add(Card(logging,Row(Ui.T("Events and timing","События и время"),openLog,
            Ui.T("Key release, recording and transcription. No audio or dictated text.","Отпускание клавиши, запись и распознавание. Без аудио и текста диктовок."))));
        Label(Ui.T("Output","Вывод"));
        var method=Choose(new[]{Ui.T("Clipboard (auto)","Буфер обмена (авто)"),Ui.T("Simulate typing","Эмуляция клавиатуры")}.ToList(),prefs.KeyboardInput?1:0,i=>{
            var next=prefs.Clone();next.KeyboardInput=i==1;Apply(next);
        });
        var clipboard=Choose(new[]{Ui.T("Restore clipboard","Восстанавливать"),Ui.T("Keep dictated text","Оставлять диктовку")}.ToList(),prefs.KeepDictation?1:0,i=>{
            var next=prefs.Clone();next.KeepDictation=i==1;Apply(next);
        });
        method.IsEnabled=!switching && !engine.Busy && !learning;
        clipboard.IsEnabled=method.IsEnabled && !prefs.KeyboardInput;
        content.Children.Add(Card(Row(Ui.T("Insertion method","Метод вставки"),method,prefs.KeyboardInput?
            Ui.T("Type without using the clipboard.","Ввод без буфера обмена."):Ui.T("Vox picks the paste command for the active field.","Vox выберет команду вставки по полю ввода.")),Rule(),
            Row(Ui.T("After pasting","После вставки"),clipboard,prefs.KeyboardInput?Ui.T("Clipboard is not used.","Буфер не используется."):
                prefs.KeepDictation?Ui.T("Dictated text stays on the clipboard.","В буфере останется текст диктовки."):Ui.T("Vox restores the previous clipboard contents.","Vox вернёт прежнее содержимое буфера."))));
        Label(Ui.T("History","История"));
        var keep=Btn(prefs.History?Ui.T("On","Включено"):Ui.T("Off","Выключено"),()=>{
            prefs.History=!prefs.History;prefs.Save();Render();
        },prefs.History);
        var days=new[]{1,7,30,90,0};
        var retention=Choose(new[]{Ui.T("1 day","1 день"),Ui.T("7 days","7 дней"),Ui.T("30 days","30 дней"),Ui.T("90 days","90 дней"),Ui.T("Forever","Бессрочно")}.ToList(),Array.IndexOf(days,prefs.Days),i=>{
            if(days[i]!=0 && (prefs.Days==0 || days[i]<prefs.Days) &&
                !Confirm(Ui.T("Delete entries older than the new retention period?","Удалить записи старше нового срока?"))){Render();return;}
            prefs.Days=days[i];prefs.Save();db.Prune(prefs.Days);
        });
        content.Children.Add(Card(Row(Ui.T("Save dictations","Сохранять диктовки"),keep,Ui.T("On this PC, without audio","На этом компьютере, без аудио")),Rule(),Row(Ui.T("Keep history for","Срок хранения"),retention)));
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
                if(p.ExitCode!=0)Say(Ui.T("No signal. Check the device and microphone permissions.","Нет сигнала. Проверьте устройство и доступ к микрофону."));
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
