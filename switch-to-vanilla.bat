@echo off
setlocal
call "%~dp0play-hoi4-real-calendar.bat" restore %*
exit /b %ERRORLEVEL%
