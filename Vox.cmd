@echo off
cd /d "%~dp0"
chcp 65001 >nul
vox.exe --global
if errorlevel 1 pause
