@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0runtime_probe\switch_to_vanilla.ps1" %*
if errorlevel 1 (
    echo.
    echo Switch failed. Review the message above.
    pause
)
