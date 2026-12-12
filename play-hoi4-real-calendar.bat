@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0runtime_probe\play.ps1" %*
if errorlevel 1 (
    echo.
    echo Launch failed. Review the message above.
    pause
)
