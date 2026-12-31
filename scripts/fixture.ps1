# Isolated test binary. Run only after build.ps1 and app.ps1.
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
Set-Location "$PSScriptRoot/.."
$env:Path="$env:ProgramFiles\LLVM\bin;$env:Path"
$test="$pwd\.local\fixture"
New-Item -ItemType Directory -Force "$test\src","$test\native","$test\.local\tinyasr\target\release" | Out-Null
Copy-Item src/*.blood "$test\src" -Force
# Slow reload and timing diagnostics only in the QA binary.
$source=Get-Content native/windows.c -Raw
$source.Replace('tinyasr_models *vox_load(void) {','tinyasr_models *vox_load(void) {
    static int count;
    if(count++ && GetEnvironmentVariableW(L"VOX_QA_SLOW",NULL,0)) Sleep(850);
    uint64_t start=vox_now();').Replace('if (model) tinyasr_set_threads(model, 4);','if (model) tinyasr_set_threads(model, 4);
    fprintf(stderr,"qa_load=%llu ok=%d\n",(unsigned long long)(vox_now()-start),model!=NULL);') | Set-Content "$test\native\windows.c"
Copy-Item package.blood $test -Force
Copy-Item .local/tinyasr/include "$test\.local\tinyasr" -Recurse -Force
Copy-Item .local/tinyasr/target/release/tinyasr.lib "$test\.local\tinyasr\target\release" -Force
clang-cl /nologo /std:c++17 /EHsc /utf-8 /MD /O2 /c tests/fixture.cpp "/Fo$test\desktop.obj"
llvm-lib "/out:$test\.local\desktop.lib" "$test\desktop.obj"
Push-Location $test
try { blood build; Copy-Item vox.exe VoxCore.exe -Force } finally {Pop-Location}
Copy-Item dist/Vox.exe "$test\vox.exe" -Force
