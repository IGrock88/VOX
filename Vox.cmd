@echo off
cd /d "%~dp0"
chcp 65001 >nul
vox.exe --mic
if errorlevel 1 pause
