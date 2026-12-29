$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location "$PSScriptRoot/.."
$env:Path="$env:ProgramFiles\LLVM\bin;$env:Path"
foreach ($name in 'session','target') {
    clang-cl /nologo /std:c++17 /EHsc /utf-8 /MD "tests/$name.cpp" "/Fo.local/$name.obj" "/Fe.local/$name.exe" /link user32.lib ole32.lib oleaut32.lib uuid.lib shell32.lib gdi32.lib winmm.lib
}
& .\.local\session.exe
