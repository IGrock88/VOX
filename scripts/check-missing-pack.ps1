# Run after fixture.ps1. Only the isolated WAV worker receives synthetic hotkeys.
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
& "$PSScriptRoot/measure-idle.ps1" -BuildOnly
$dir=(New-Item -ItemType Directory ".local/pack-test-$([guid]::NewGuid())").FullName
New-Item -ItemType Directory "$dir/Packages" | Out-Null
Copy-Item .local/fixture/Measure.exe,.local/fixture/VoxCore.exe,.local/fixture/fixture.wav $dir
Copy-Item .local/en-ru-uk.tzf.gz,.local/silero_vad.onnx.gz "$dir/Packages"
'<Preferences><InterfaceLanguage>ru</InterfaceLanguage><Key>Ctrl+Shift+F22</Key><Diagnostics>true</Diagnostics><ShowResultNotice>false</ShowResultNotice><History>false</History></Preferences>' | Set-Content "$dir/settings.xml"
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class PackTest {
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent,IntPtr after,string cls,string title);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w,out int id);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr w,int msg,int key,int arg);
    public static void Press(int id,int key){
        IntPtr w=IntPtr.Zero;
        while((w=FindWindowEx(IntPtr.Zero,w,"VoxIndicator",null))!=IntPtr.Zero){
            int pid;
            GetWindowThreadProcessId(w,out pid);
            if(pid==id && PostMessage(w,0x312,key,0))return;
        }
        throw new Exception("Missing worker window");
    }
}
'@
function Wait-EventLine($pattern){
    for($i=0;$i -lt 80;$i++){
        if((Test-Path "$dir/diagnostics.log") -and (Select-String -Path "$dir/diagnostics.log" -Pattern $pattern -Quiet)){return}
        Start-Sleep -Milliseconds 100
    }
    throw "Missing event $pattern"
}
function Test-Worker($mode){
    $core=Get-CimInstance Win32_Process -Filter "ParentProcessId=$($p.Id) AND Name='VoxCore.exe'"
    if($core.ExecutablePath -ne "$dir\VoxCore.exe" -or !$core.CommandLine.Contains("$mode ")){throw "Expected $mode"}
    $id=$core.ProcessId
    [PackTest]::Press($id,1)
    if($mode -eq '--host-empty'){
        Wait-EventLine "pid=$id .* missing_pack "
        if(Select-String -Path "$dir/diagnostics.log" -Pattern "pid=$id .* mic_started " -Quiet){throw 'Unexpected capture'}
    }else{
        Wait-EventLine "pid=$id .* mic_started "
        [PackTest]::Press($id,2)
        Wait-EventLine "pid=$id .* idle "
    }
    Write-Host "OK $mode"
}
function Invoke-Button($name,[switch]$Dialog){
    $p.Refresh()
    $root=[Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
    $scope=[Windows.Automation.TreeScope]::Descendants
    if($Dialog){
        $root=$root.FindFirst($scope,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::Window))
    }
    $button=$root.FindFirst($scope,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty,$name))
    $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 600
}
$p=Start-Process "$dir/Measure.exe" -ArgumentList '--qa --startup' -PassThru
try{
    Wait-EventLine ' ready '
    Test-Worker '--host-empty'
    Start-Process "$dir/Measure.exe" -ArgumentList '--qa' -Wait
    Start-Sleep -Seconds 2
    Invoke-Button 'Установить'
    Start-Sleep -Seconds 2
    Test-Worker '--host'
    Invoke-Button 'Удалить'
    Invoke-Button 'Удалить' -Dialog
    Test-Worker '--host-empty'
    Invoke-Button 'Настройки'
    Invoke-Button 'Ctrl+Shift+F22'
    [void][PackTest]::PostMessage($p.MainWindowHandle,0x100,132,1) # F21
    [void][PackTest]::PostMessage($p.MainWindowHandle,0x101,132,1)
    Start-Sleep -Seconds 1
    if(([xml](Get-Content "$dir/settings.xml" -Raw)).Preferences.Key -ne 'F21'){throw 'Reassignment failed'}
    Test-Worker '--host-empty'
    Invoke-Button 'Выйти из Vox'
    if(!$p.WaitForExit(4000)){throw 'Exit timeout'}
}finally{
    if(!$p.HasExited){Stop-Process -InputObject $p -Force; $p.WaitForExit()}
    Get-Process VoxCore -ErrorAction SilentlyContinue | Where-Object Path -eq "$dir\VoxCore.exe" | Wait-Process -Timeout 5
    if($dir -like "$PWD\.local\pack-test-*" -and (Resolve-Path -LiteralPath $dir).Path -eq $dir){
        Remove-Item -LiteralPath $dir -Recurse -Force
    }
}
