@echo off
setlocal
set "ROOT=%~dp0"
set "MANAGER=%ROOT%manager\dist\hoirc_manager.exe"

if not exist "%MANAGER%" (
  echo Building the offline profile manager...
  dotnet publish "%ROOT%manager\HoircManager.csproj" -c Release -o "%ROOT%manager\dist" --configfile "%ROOT%manager\NuGet.Config"
  if errorlevel 1 (
    echo.
    echo Manager build failed.
    pause
    exit /b 1
  )
)

set "DIRECT="
for %%C in (install status scan verify restore help -h --help) do (
  if /I "%~1"=="%%C" set "DIRECT=1"
)

if defined DIRECT (
  "%MANAGER%" %*
) else (
  "%MANAGER%" manage %*
)
set "RESULT=%ERRORLEVEL%"
if not "%RESULT%"=="0" (
    echo.
  echo HOIRC operation did not complete. Review the message above.
    pause
)
exit /b %RESULT%
