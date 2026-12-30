# Run after scripts/app.ps1. Include verified offline packages on this PC.
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
$release=New-Item -ItemType Directory -Force dist/Packages
foreach($name in 'en-ru-uk.tzf','fr-de.tzf','kk-ky.tzf','en-es-it-pt.tzf','silero_vad.onnx'){
    Copy-Item -LiteralPath ".local/$name.gz" -Destination $release.FullName -Force
}
Copy-Item .local/tinyasr/LICENSE dist/TinyASR-LICENSE.txt -Force
Copy-Item .local/tinyasr/README.md dist/TinyASR-README.md -Force
Copy-Item START.md dist/START.md -Force
$files='dist/Vox.exe','dist/VoxCore.exe','dist/TinyASR-LICENSE.txt','dist/TinyASR-README.md','dist/START.md'
Compress-Archive -Path $files -DestinationPath dist/Vox-Windows-x64.zip -CompressionLevel Fastest -Force
Compress-Archive -Path ($files+'dist/Packages') -DestinationPath dist/Vox-Windows-x64-offline.zip -CompressionLevel Fastest -Force
