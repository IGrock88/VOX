# Run after fixture.ps1. Isolated files, simulated hotkeys, no recording or external paste.
param([switch]$Baseline,[int]$Cycles=3)
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
$dir="$PWD\.local\idle-test"
New-Item -ItemType Directory -Force "$dir\.local" | Out-Null
Copy-Item .local/en-ru-uk.tzf,.local/silero_vad.onnx "$dir\.local" -Force
Copy-Item .local/short.wav "$dir\fixture.wav" -Force
$binary=if($Baseline){'Before.exe'}else{'VoxCore.exe'}
Add-Type -Name Keys -Namespace Idle -MemberDefinition '[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool PostMessageW(System.IntPtr hwnd,uint msg,int wp,int lp);'
function Send-Key([int]$Key=1){
    if(![Idle.Keys]::PostMessageW($window,0x312,$Key,0)){throw 'hotkey failed'}
}
function Expect-Line($Pattern){
    do {
        $task=$p.StandardOutput.ReadLineAsync()
        if(!$task.Wait(6000) -or !$task.Result){throw "Timeout or EOF, expected $Pattern"}
        if($task.Result -like 'diag *'){
            if($Mode -ne 'hold' -or $task.Result -notmatch '^diag [\d-]+ [\d:.]+ pid=\d+ session=(\d+) ([a-z_]+) ms=\d+$'){throw 'Unexpected diagnostic data'}
            $events.Add("$($Matches[1])/$($Matches[2])")
        }
    }while($task.Result -like 'level *' -or $task.Result -like 'diag *')
    if($task.Result -notmatch $Pattern){throw "Unexpected event $($task.Result.Split(' ')[0]), expected $Pattern"}
    return $task.Result
}
function Test-Worker($Mode){
    $hostFlag=if($Mode -eq 'hold'){'--host-hold'}else{'--host'}
    $info=[Diagnostics.ProcessStartInfo]::new("$PWD\.local\fixture\$binary","$hostFlag en-ru-uk ru 0 Ctrl+Shift+F22 $PID")
    $info.WorkingDirectory=$dir
    $info.UseShellExecute=$false
    $info.RedirectStandardOutput=$info.RedirectStandardInput=$info.RedirectStandardError=$info.CreateNoWindow=$true
    $info.StandardOutputEncoding=[Text.Encoding]::UTF8
    $info.EnvironmentVariables['VOX_IDLE_MINUTES']=if($Mode -eq 'warm'){'0'}else{'1'}
    $info.EnvironmentVariables['VOX_QA_FAST']='1'
    if($Mode -in 'slow','exit','hold'){$info.EnvironmentVariables['VOX_QA_SLOW']='1'}
    $events=[Collections.Generic.List[string]]::new()
    if($Mode -eq 'hold'){$info.EnvironmentVariables['VOX_DIAGNOSTICS']='1'}
    $p=[Diagnostics.Process]::Start($info)
    $window=0
    try {
        $window=[IntPtr][long]((Expect-Line '^ready \d+$').Split(' ')[1])
        Start-Sleep -Milliseconds 500
        if($Mode -eq 'exit'){
            Send-Key
            $null=Expect-Line '^record$'
            Start-Sleep -Milliseconds 100
        }else{
            if($Mode -eq 'slow'){
                Send-Key
                $null=Expect-Line '^record$'
                Start-Sleep -Milliseconds 100
                Send-Key 2
                $null=Expect-Line '^idle$'
                Send-Key
                $null=Expect-Line '^record$'
                Send-Key
                $null=Expect-Line '^decode$'
                Send-Key 2
                $null=Expect-Line '^idle$'
                Start-Sleep -Milliseconds 500
                $model="$dir\.local\en-ru-uk.tzf"
                Move-Item -LiteralPath $model -Destination "$model.tmp" -Force
                try{
                    Send-Key
                    $null=Expect-Line '^record$'
                    $null=Expect-Line '^model-error$'
                    $null=Expect-Line '^idle$'
                }finally{Move-Item -LiteralPath "$model.tmp" -Destination $model -Force}
                'OK cancellation, immediate retry, missing package'
            }
            foreach($i in 1..$Cycles){
                if($Mode -eq 'hold' -and $i -eq 3){
                    $p.StandardInput.Write('D');$p.StandardInput.Flush()
                    Start-Sleep -Milliseconds 100
                }
                $watch=[Diagnostics.Stopwatch]::StartNew()
                Send-Key
                $null=Expect-Line '^record$'
                $start=$watch.ElapsedMilliseconds
                if($Mode -ne 'hold'){
                    Start-Sleep -Milliseconds 40
                    $watch.Restart()
                    Send-Key
                }
                $null=Expect-Line '^decode$'
                $result=Expect-Line '^manual \d+ Сегодня хорошая погода.*после работы'
                $duration=$watch.ElapsedMilliseconds
                if($script:reference -and $script:reference -cne $result){throw 'Transcript changed'}
                $script:reference=$result
                $null=Expect-Line '^idle$'
                Start-Sleep -Milliseconds 500
                $p.Refresh()
                "$Mode start=$start result=$duration WS=$([Math]::Round($p.WorkingSet64/1MB,1)) handles=$($p.HandleCount)"
            }
            if($Mode -eq 'slow'){
                $p.StandardInput.Write('T');$p.StandardInput.Flush()
                $null=Expect-Line '^test$'
                Start-Sleep -Milliseconds 1100
                $p.StandardInput.Write('T');$p.StandardInput.Flush()
                $null=Expect-Line '^decode$'
                $null=Expect-Line '^sample Сегодня хорошая погода'
                $null=Expect-Line '^idle$'
            }
        }
    }finally{
        if($window){[void][Idle.Keys]::PostMessageW($window,16,0,0)}
        if(!$p.WaitForExit(4000)){$p.Kill();throw 'exit timeout'}
        $log=$p.StandardError.ReadToEnd()
        $code=$p.ExitCode
        $p.Dispose()
        if($code){throw "Exit $code"}
    }
    if($Mode -eq 'hold'){
        foreach($i in 1,2){
            $sequence=($events | Where-Object {$_ -like "$i/*"}) -join ' '
            if($sequence -notmatch 'hold_start.*mic_started.*key_up_poll.*mic_stopped.*pending_after_release.*reload_done.*decode_start.*decode_done.*manual.*idle'){throw $sequence}
        }
        if($events -like '3/*'){throw 'Events after disabling diagnostics'}
        'OK: key release, mic stop, pending reload, decode, delivery, live disable'
    }
    $loads=[regex]::Matches($log,'qa_load=\d+ ok=1')
    if(!$Baseline){
        $expected=switch($Mode){warm {1} cold {1+$Cycles} hold {4} exit {2} slow {7}}
        if($loads.Count -ne $expected){throw "$Mode load count $($loads.Count) expected $expected"}
        if($Mode -eq 'slow' -and $log -notmatch 'qa_load=\d+ ok=0'){throw 'Missing error'}
    }
    ($log.Split([char]10) | Where-Object {$_ -match '^(load_ms|qa_load)='}) -join ' '
}
Test-Worker warm
if(!$Baseline){
    Test-Worker cold
    if($Cycles -eq 3){foreach($mode in 'slow','hold','exit'){Test-Worker $mode}}
}
