# Requires scripts/fixture.ps1. Never use the personal profile or a physical microphone.
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
& "$PSScriptRoot/measure-idle.ps1" -BuildOnly
$dir="$PWD\.local\fixture"
$exe="$dir\Measure.exe"
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
function Find-Control($Name,[switch]$Id){
    $p.Refresh()
    $root=[Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
    $property=if($Id){[Windows.Automation.AutomationElement]::AutomationIdProperty}else{[Windows.Automation.AutomationElement]::NameProperty}
    $root.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.PropertyCondition]::new($property,$Name))
}
function Invoke-Control($button){
    $button.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 400
}
function Read-Settings {([xml](Get-Content "$dir/settings.xml" -Raw)).Preferences}
function Test-Language($Background){
    '<Preferences><Key>Ctrl+Shift+F23</Key><Language>uk</Language><History>false</History></Preferences>' | Set-Content "$dir/settings.xml"
    $flags=if($Background){'--qa --startup'}else{'--qa'}
    $p=Start-Process $exe -ArgumentList $flags -PassThru
    try{
        Start-Sleep -Seconds 2
        if($Background){
            $p.Refresh()
            if($p.MainWindowHandle -ne [IntPtr]::Zero){throw 'Unexpected startup window'}
            Start-Process $exe -ArgumentList '--qa' -Wait
            Start-Sleep -Seconds 1
        }
        if(!(Find-Control 'Русский') -or !(Find-Control 'Choose a display language')){throw 'Missing bilingual choice'}
        Invoke-Control (Find-Control 'English')
        Start-Sleep -Seconds 4
        if((Read-Settings).InterfaceLanguage -ne 'en' -or !(Find-Control 'Settings')){throw 'First choice'}
        $worker=(Get-CimInstance Win32_Process -Filter "ParentProcessId=$($p.Id) AND Name='VoxCore.exe'").ProcessId
        if(!$worker){throw 'Worker failed to start'}
        Invoke-Control (Find-Control 'Settings')
        $selector=Find-Control 'InterfaceLanguage' -Id
        $selector.GetCurrentPattern([Windows.Automation.ExpandCollapsePattern]::Pattern).Expand()
        Start-Sleep -Milliseconds 300
        $ru=$selector.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.AndCondition]::new(
            [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty,'Русский'),
            [Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::ControlTypeProperty,[Windows.Automation.ControlType]::ListItem)))
        $ru.GetCurrentPattern([Windows.Automation.SelectionItemPattern]::Pattern).Select()
        Start-Sleep -Milliseconds 600
        $settings=Read-Settings
        if($settings.InterfaceLanguage -ne 'ru' -or $settings.Language -ne 'uk' -or !(Find-Control 'Настройки') -or !(Get-Process -Id $worker)){throw 'Live switch'}
        Invoke-Control (Find-Control Exit -Id)
        if(!$p.WaitForExit(4000)){throw 'Exit timeout'}
        $p=Start-Process $exe -ArgumentList '--qa' -PassThru
        Start-Sleep -Seconds 5
        if(!(Find-Control 'Настройки') -or (Find-Control 'Choose a display language')){throw 'Persistence'}
        Invoke-Control (Find-Control Exit -Id)
        if(!$p.WaitForExit(4000)){throw 'Exit timeout'}
        "OK: first choice, EN to RU, same worker, speech uk, restart, startup=$Background"
    }finally{
        if(!$p.HasExited){$p.Kill()}
        $p.Dispose()
    }
}
Test-Language $false
Test-Language $true
