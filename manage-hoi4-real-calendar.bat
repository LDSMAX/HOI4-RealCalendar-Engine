@echo off
setlocal
set "ROOT=%~dp0"
set "MANAGER=%ROOT%manager\bin\Release\net7.0-windows\hoirc_manager.exe"

if not exist "%MANAGER%" (
  echo Building the offline profile manager...
  dotnet build "%ROOT%manager\HoircManager.csproj" -c Release --configfile "%ROOT%manager\NuGet.Config"
  if errorlevel 1 (
    echo.
    echo Manager build failed.
    pause
    exit /b 1
  )
)

"%MANAGER%" manage %*
set "RESULT=%ERRORLEVEL%"
if not "%RESULT%"=="0" (
  echo.
  echo HOIRC manager did not complete adaptation.
  pause
)
exit /b %RESULT%
