@echo off
cd /d "%~dp0"
if not exist "dist\Vox.exe" (
    echo Build Vox first with pwsh -File scripts/app.ps1
    pause
    exit /b 1
)
start "" "dist\Vox.exe"
