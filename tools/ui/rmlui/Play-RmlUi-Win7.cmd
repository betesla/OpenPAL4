@echo off
setlocal
if not exist "%~dp0OpenPAL4-Launcher.exe" (
    echo Missing: "%~dp0OpenPAL4-Launcher.exe"
    pause
    exit /b 1
)
start "" "%~dp0OpenPAL4-Launcher.exe" --start
