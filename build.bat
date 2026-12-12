@echo off
setlocal
cd /d "%~dp0"
if exist build rmdir /s /q build
cmake -S . -B build -G Ninja
if errorlevel 1 exit /b 1
cmake --build build
if errorlevel 1 exit /b 1
ctest --test-dir build --output-on-failure
exit /b %errorlevel%
