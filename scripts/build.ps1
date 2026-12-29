# PowerShell 7
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
Set-Location "$PSScriptRoot/.."
$target = 'x86_64-pc-windows-msvc'
$version = "1.101.0-$target"
$localRust = "$pwd\.local\rustc-$version\rustc\bin"
if (Test-Path "$localRust\rustc.exe") {
    $env:Path = "$localRust;$pwd\.local\cargo-$version\cargo\bin;$env:Path"
}
$env:Path = "$env:ProgramFiles\LLVM\bin;$env:Path"
$revision = 'c2e03f26442ab2e4b9e14c3919a85eede2f86d84'
New-Item -ItemType Directory -Force .local | Out-Null
if (!(Test-Path .local/tinyasr/.git)) {
    git init -q .local/tinyasr
    git -C .local/tinyasr remote add origin https://github.com/dkaraush/tinyasr.git
}
if (!(Test-Path .local/tinyasr/include/tinyasr.h)) {
    git -C .local/tinyasr sparse-checkout set src include
    git -C .local/tinyasr fetch --depth=1 --filter=blob:none origin $revision
    git -C .local/tinyasr checkout --detach $revision
}
if ((git -C .local/tinyasr rev-parse HEAD) -ne $revision) { throw 'Unexpected TinyASR revision' }
rustc --version
cargo build --manifest-path .local/tinyasr/Cargo.toml --offline --release --features c-api
clang-cl /nologo /std:c++17 /EHsc /utf-8 /MD /O2 /c native/desktop.cpp /Fo.local/desktop.obj
llvm-lib /out:.local/desktop.lib .local/desktop.obj
blood test
blood check
blood lint
blood build
