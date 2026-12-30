# Package the WPF frontend with the existing Blood worker.
param([switch]$SkipCore)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location "$PSScriptRoot/.."
if (!$SkipCore) { & "$PSScriptRoot/build.ps1" }
$framework="$env:windir\Microsoft.NET\Framework64\v4.0.30319"
New-Item -ItemType Directory -Force dist | Out-Null
Copy-Item vox.exe dist/VoxCore.exe -Force
$refs=@('PresentationCore','PresentationFramework','WindowsBase') | ForEach-Object {"/reference:$framework\WPF\$_.dll"}
$src=(Get-ChildItem ui/*.cs).FullName
& "$framework\csc.exe" /nologo /target:winexe /optimize+ /platform:x64 /codepage:65001 /out:dist/Vox.exe /win32icon:assets/vox.ico /resource:ui/Shell.xaml,Shell.xaml /resource:assets/vox.ico,vox.ico /resource:assets/tray.ico,tray.ico /resource:assets/intro.zip,intro.zip /reference:System.Xaml.dll,System.Drawing.dll,System.Windows.Forms.dll,System.IO.Compression.dll,System.Net.Http.dll @refs @src
