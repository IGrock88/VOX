# Runs only the isolated QA instance. No real Windows startup registration.
param([string]$Exe="$PSScriptRoot/../dist/Vox.exe")
$ErrorActionPreference='Stop'
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$exe=(Resolve-Path $Exe).Path
$key='HKCU:\Software\Vox-QA\Startup'
function Get-VoxQaRun {
    (Get-ItemProperty -LiteralPath $key -ErrorAction SilentlyContinue).VoxDesktop
}
function Find-VoxControl($window,$name){
    $condition=[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::NameProperty,$name)
    $window.FindFirst([Windows.Automation.TreeScope]::Descendants,$condition)
}
if(Get-VoxQaRun){throw 'QA startup value already exists'}
foreach($enable in $true,$false){
    $p=Start-Process $exe -ArgumentList '--qa --startup' -WindowStyle Normal -PassThru
    $window=$null
    try{
        foreach($i in 1..20){
            Start-Sleep -Milliseconds 100
            $p.Refresh()
            if($p.HasExited -or $p.MainWindowHandle -ne [IntPtr]::Zero){throw 'Unexpected window or another QA instance'}
        }
        Start-Process $exe -ArgumentList '--qa --startup' -WindowStyle Normal -Wait
        Start-Sleep -Milliseconds 550
        $p.Refresh()
        if($p.MainWindowHandle -ne [IntPtr]::Zero){throw 'Second startup showed window'}
        Start-Process $exe -ArgumentList '--qa' -WindowStyle Normal -Wait
        Start-Sleep -Milliseconds 850
        $p.Refresh()
        $window=[Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
        if(Find-VoxControl $window 'Choose a display language'){
            (Find-VoxControl $window 'Русский').GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Seconds 1
            $p.Refresh()
            $window=[Windows.Automation.AutomationElement]::FromHandle($p.MainWindowHandle)
        }
        $settings=Find-VoxControl $window 'Настройки'
        $label='Запускать при входе в Windows'
        if(!$settings){$settings=Find-VoxControl $window 'Settings';$label='Start Vox when I sign in to Windows'}
        $settings.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
        Start-Sleep -Milliseconds 400
        $check=(Find-VoxControl $window $label).GetCurrentPattern([Windows.Automation.TogglePattern]::Pattern)
        if(($check.Current.ToggleState -eq 'On') -eq $enable){throw 'Wrong initial state'}
        $check.Toggle()
        Start-Sleep -Milliseconds 300
        if(($check.Current.ToggleState -eq 'On') -ne $enable){throw 'Wrong toggle state'}
        $value=Get-VoxQaRun
        if($enable -and $value -ne ('"'+$exe+'" --startup')){throw 'Unexpected command'}
        if(!$enable -and $value){throw 'Startup not removed'}
        Write-Output "OK: tray, duplicate, reopen, checkbox=$enable"
    } finally {
        if($window){
            $exit=$window.FindFirst([Windows.Automation.TreeScope]::Descendants,[Windows.Automation.PropertyCondition]::new([Windows.Automation.AutomationElement]::AutomationIdProperty,'Exit'))
            $exit.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
            if(!$p.WaitForExit(3000)){throw 'QA exit timeout'}
        }
    }
}
