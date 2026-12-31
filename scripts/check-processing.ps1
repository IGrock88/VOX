# Run scripts/fixtures.ps1, build.ps1 and fixture.ps1 first. No mic or real paste.
param([switch]$TenMinutes)
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
$dir="$PWD\.local\fixture"
if($TenMinutes){
    # Synthetic speech after 2 min and again in the final seconds of a 10 min capture.
    ffmpeg -loglevel error -y -i .local/terms.wav -i .local/short.wav -filter_complex '[0:a]adelay=130000:all=1[a];[1:a]adelay=593000:all=1[b];[a][b]amix=inputs=2:normalize=0,apad=whole_dur=600' -t 600 -ar 16000 -ac 1 "$dir\fixture.wav"
    if($LASTEXITCODE){throw 'Fixture generation failed'}
}else{
    Copy-Item .local/short.wav "$dir\fixture.wav" -Force
}
Copy-Item .local/en-ru-uk.tzf,.local/silero_vad.onnx "$dir\.local" -Force
Add-Type -Name Window -Namespace Fixture -MemberDefinition @"
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool PostMessageW(System.IntPtr hwnd, uint msg, int wp, int lp);
"@
$info=[Diagnostics.ProcessStartInfo]::new("$dir\VoxCore.exe","--host en-ru-uk ru 0 Ctrl+Shift+F23 $PID")
$info.WorkingDirectory=$dir
$info.UseShellExecute=$false
$info.RedirectStandardOutput=$info.RedirectStandardInput=$info.CreateNoWindow=$true
$info.StandardOutputEncoding=[Text.Encoding]::UTF8
$info.EnvironmentVariables['VOX_RULES']="CS`nсегодня=Сегодняшняя"
$process=[Diagnostics.Process]::Start($info)
function Read-FixtureEvent {
    $next=$process.StandardOutput.ReadLineAsync()
    if(!$next.Wait(45000) -or !$next.Result){throw 'Missing event'}
    $next.Result
}
try {
    $ready=Read-FixtureEvent
    if($ready -notmatch '^ready (\d+)$'){throw $ready}
    $window=[IntPtr][long]$Matches[1]
    foreach($event in 'record','decode'){
        if(![Fixture.Window]::PostMessageW($window,0x312,1,0)){throw 'Hotkey'}
        $line=Read-FixtureEvent
        if($line -ne $event){throw $line}
        Start-Sleep -Milliseconds 160
    }
    $pair=Read-FixtureEvent
    if($TenMinutes){
        if($pair -notmatch '^manual 600000 .*проект.*хорошая погода.*после работы'){throw 'Missing speech in ten-minute capture'}
        'OK: 600000 ms, both speech segments present'
    }elseif($pair -notmatch '^manual \d+ Сегодня хорошая (.+)\tСегодняшняя хорошая \1$'){throw $pair}
    'OK: synthetic WAV to TinyASR, rules, original and processed event'
} finally {
    if($window){[void][Fixture.Window]::PostMessageW($window,16,0,0)}
    if(!$process.WaitForExit(2500)){$process.Kill()}
    $process.Dispose()
}
