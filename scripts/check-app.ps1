$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location "$PSScriptRoot/.."
$framework="$env:windir\Microsoft.NET\Framework64\v4.0.30319"
$refs=@('PresentationCore','PresentationFramework','WindowsBase') | ForEach-Object {"/reference:$framework\WPF\$_.dll"}
$src=(Get-ChildItem ui/*.cs).FullName
Copy-Item dist/VoxCore.exe .local/VoxCore.exe -Force
& "$framework\csc.exe" /nologo /target:exe /main:DesktopChecks /platform:x64 /codepage:65001 /out:.local/Checks.exe /resource:ui/Shell.xaml,Shell.xaml /resource:assets/vox.ico,vox.ico /reference:System.Xaml.dll,System.Drawing.dll,System.Windows.Forms.dll,System.IO.Compression.dll,System.Net.Http.dll @refs @src tests\DesktopChecks.cs
& .\.local\Checks.exe
