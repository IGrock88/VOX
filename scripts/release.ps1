# Run after scripts/app.ps1 and scripts/check-app.ps1.
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force dist/Packages | Out-Null
$packages=foreach($name in 'en-ru-uk.tzf','fr-de.tzf','kk-ky.tzf','en-es-it-pt.tzf','silero_vad.onnx'){
    Copy-Item -LiteralPath ".local/$name.gz" -Destination "dist/Packages/$name.gz" -Force
    "Packages/$name.gz"
}
Copy-Item .local/tinyasr/LICENSE dist/TinyASR-LICENSE.txt -Force
Copy-Item .local/tinyasr/README.md dist/TinyASR-README.md -Force
Copy-Item START.md,README.md,README.ru.md,licenses/Silero-VAD-LICENSE.txt dist -Force
$files='Vox.exe','VoxCore.exe','README.md','README.ru.md','START.md','TinyASR-LICENSE.txt','TinyASR-README.md','Silero-VAD-LICENSE.txt'

# Include only named release files, even if dist or Packages contains other data.
function New-VoxArchive([string]$Name,[string[]]$Entries) {
    $tmp="$PWD/dist/$Name.tmp"
    $stream=[IO.File]::Create($tmp)
    try {
        $zip=[IO.Compression.ZipArchive]::new($stream,[IO.Compression.ZipArchiveMode]::Create)
        try {
            foreach($entry in $Entries){
                [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$PWD/dist/$entry",$entry,[IO.Compression.CompressionLevel]::Fastest)
            }
        } finally { $zip.Dispose() }
    } finally { $stream.Dispose() }
    Move-Item -LiteralPath $tmp -Destination "$PWD/dist/$Name" -Force
}
New-VoxArchive 'Vox-Windows-x64.zip' $files
New-VoxArchive 'Vox-Windows-x64-offline.zip' ($files+$packages)
