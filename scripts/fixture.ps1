# Isolated test binary. Run only after build.ps1 and app.ps1.
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location "$PSScriptRoot/.."
$env:Path="$env:ProgramFiles\LLVM\bin;$env:Path"
$test="$pwd\.local\fixture"
New-Item -ItemType Directory -Force "$test\src","$test\native","$test\.local\tinyasr\target\release" | Out-Null
Copy-Item src/*.blood "$test\src" -Force
Copy-Item native/windows.c "$test\native" -Force
Copy-Item package.blood $test -Force
Copy-Item .local/tinyasr/include "$test\.local\tinyasr" -Recurse -Force
Copy-Item .local/tinyasr/target/release/tinyasr.lib "$test\.local\tinyasr\target\release" -Force
clang-cl /nologo /std:c++17 /EHsc /utf-8 /MD /O2 /c tests/fixture.cpp "/Fo$test\desktop.obj"
llvm-lib "/out:$test\.local\desktop.lib" "$test\desktop.obj"
Push-Location $test
try { blood build; Copy-Item vox.exe VoxCore.exe -Force } finally {Pop-Location}
Copy-Item dist/Vox.exe "$test\vox.exe" -Force
