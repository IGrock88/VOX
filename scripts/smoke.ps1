# Requires scripts/fixtures.ps1, scripts/models.ps1 and a built vox.exe
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
Set-Location "$PSScriptRoot/.."
$exe = "$pwd\vox.exe"
$root = "$pwd\.local"
$testDir = Join-Path $root ([guid]::NewGuid().ToString())
New-Item -ItemType Directory "$testDir\.local" | Out-Null
Push-Location $testDir
try {
    Copy-Item "$root\silero_vad.onnx" .local
    foreach ($case in 'missing','corrupt') {
        if ($case -eq 'corrupt') { Set-Content .local/en-ru-uk.tzf 'broken' }
        $message = & $exe "$root\short.wav" 2>&1
        if ($LASTEXITCODE -ne 2 -or "$message" -notmatch 'Ошибка модели') { throw $case }
        Write-Host "OK: $case"
    }
    Copy-Item "$root\en-ru-uk.tzf" .local -Force
    $out = & $exe "$root\silence.wav" 2> silence.txt
    if ($LASTEXITCODE -or $out -or !(Select-String 'Речь не обнаружена' silence.txt)) { throw 'silence' }
    $out = & $exe missing.wav silence.txt "$root\short.wav" 2> errors.txt
    if ($LASTEXITCODE -ne 1 -or "$out" -notmatch 'хорошая погода') { throw 'recovery' }
    $files = @("$root\short.wav") * 10
    $out = & $exe @files 2> timings.txt
    if ($LASTEXITCODE -or $out.Count -ne 10 -or ($out | Select-Object -Unique).Count -ne 1) { throw 'repeat' }
    Write-Host 'OK: silence, recovery, 10 consecutive decodes'
} finally {
    Pop-Location
    if ((Split-Path (Resolve-Path $testDir).Path -Parent) -eq $root) {
        Remove-Item -LiteralPath $testDir -Recurse -Force
    }
}
