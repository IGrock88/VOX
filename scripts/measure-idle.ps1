# After build.ps1 and fixture.ps1. Use an independent test profile with synthetic audio.
param([int]$Seconds=5,[switch]$ColdTray,[switch]$WaitForUnload,[switch]$BuildOnly)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location "$PSScriptRoot/.."
$dir="$PWD\.local\fixture"
if(!(Test-Path "$dir\VoxCore.exe")){throw 'Build fixture first'}
Copy-Item .local/en-ru-uk.tzf,.local/silero_vad.onnx "$dir\.local" -Force
Copy-Item .local/short.wav "$dir\fixture.wav" -Force
'<Preferences><InterfaceLanguage>ru</InterfaceLanguage><Key>Ctrl+Shift+F23</Key><UnloadMinutes>1</UnloadMinutes><History>false</History></Preferences>' | Set-Content "$dir/settings.xml"
# Compile the same shell with isolated profile and IPC names, including on the baseline revision.
$code=(Get-Content ui/App.cs -Raw).Replace('profile=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),qa?"Vox-QA":"Vox");','profile=AppDomain.CurrentDomain.BaseDirectory;').Replace('qa?"VoxQA":"VoxDesktop"','"VoxMeasure"')
if(!$code.Contains('profile=AppDomain.CurrentDomain.BaseDirectory;') -or !$code.Contains('"VoxMeasure"')){throw 'Profile isolation failed'}
$code | Set-Content "$dir\App.cs"
$framework="$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$refs=@('PresentationCore','PresentationFramework','WindowsBase') | ForEach-Object {"/reference:$framework\WPF\$_.dll"}
$src=(Get-ChildItem ui/*.cs -Exclude App.cs).FullName
& "$framework\csc.exe" /nologo /target:winexe /optimize+ /platform:x64 /codepage:65001 "/out:$dir\Measure.exe" /win32icon:assets/vox.ico /resource:ui/Shell.xaml,Shell.xaml /resource:assets/vox.ico,vox.ico /resource:assets/tray.ico,tray.ico /resource:assets/intro.zip,intro.zip /reference:System.Xaml.dll,System.Drawing.dll,System.Windows.Forms.dll,System.IO.Compression.dll,System.Net.Http.dll @refs @src "$dir\App.cs"
if($BuildOnly){return}
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
function Measure-VoxState($State){
    $ps=@($p,$core)
    $t=[Diagnostics.Stopwatch]::StartNew()
    $cpu=0
    foreach($proc in $ps){$proc.Refresh();$cpu-=$proc.TotalProcessorTime.TotalSeconds}
    Start-Sleep -Seconds $Seconds
    $ws=0
    foreach($proc in $ps){$proc.Refresh();$cpu+=$proc.TotalProcessorTime.TotalSeconds;$ws+=$proc.WorkingSet64}
    $load=$cpu*100/$t.Elapsed.TotalSeconds/[Environment]::ProcessorCount
    $private=(Get-CimInstance Win32_PerfFormattedData_PerfProc_Process -Filter "IDProcess=$($p.Id) OR IDProcess=$($core.Id)"|Measure-Object WorkingSetPrivate -Sum).Sum
    '{0}: UI={1:N1} core={2:N1} WS={3:N1} privateWS={4:N1} CPU={5:N3}%' -f $State,($p.WorkingSet64/1MB),($core.WorkingSet64/1MB),($ws/1MB),($private/1MB),$load
}
$argsList=if($ColdTray){'--qa --startup'}else{'--qa'}
$started=Get-Date
$p=Start-Process "$dir\Measure.exe" -PassThru -ArgumentList $argsList
try{
    Start-Sleep -Seconds 5
    $child=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($p.Id) AND Name='VoxCore.exe'"
    if($child){$core=Get-Process -Id $child.ProcessId}
    if(!$core -or $p.HasExited){throw 'Missing QA instance'}
    if(!$ColdTray){
        Measure-VoxState open
        if(!$p.CloseMainWindow()){throw 'Hide failed'}
        Start-Sleep -Seconds 2
    }
    Measure-VoxState tray
    if($WaitForUnload){Start-Sleep -Seconds 61;Measure-VoxState unloaded}
    foreach($i in 1..2){
        $clock=[Diagnostics.Stopwatch]::StartNew()
        $wake=[Threading.EventWaitHandle]::OpenExisting('Local\VoxMeasureShow')
        [void]$wake.Set()
        $wake.Dispose()
        do{Start-Sleep -Milliseconds 20;$p.Refresh()}until($p.MainWindowHandle -ne [IntPtr]::Zero -or $clock.ElapsedMilliseconds -gt 4000)
        "reopen_ms=$($clock.ElapsedMilliseconds)"
        Start-Sleep -Milliseconds 400
        if($p.MainWindowHandle -eq [IntPtr]::Zero){throw 'Reopen failed'}
        if($i -eq 1){
            [void]$p.CloseMainWindow()
            Start-Sleep -Seconds 2
            Measure-VoxState cycle
        }
    }
    $root=[Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
    $exit=$root.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::AutomationIdProperty,'Exit'))
    $exit.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    if(!$p.WaitForExit(4000)){throw 'Exit timeout'}
    if(!$core.WaitForExit(4000)){throw 'Core exit timeout'}
    if((Test-Path "$dir/error.txt") -and (Get-Item "$dir/error.txt").LastWriteTime -ge $started){throw 'QA exception'}
}finally{if(!$p.HasExited){$p.Kill()}}
