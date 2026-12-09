@echo off
setlocal

where msbuild >nul 2>nul
if errorlevel 1 (
    echo msbuild not found. Run this from a Visual Studio Developer Command Prompt.
    exit /b 1
)

msbuild "%~dp0FuckFileMonitor.sln" /m /p:Configuration=Release /p:Platform=x64
if errorlevel 1 exit /b 1

copy /Y "%~dp0bin\x64\Release\FuckFileMonitor.exe" "%~dp0sample\FuckFileMonitor.exe" >nul
if errorlevel 1 exit /b 1

echo Built and copied to sample\FuckFileMonitor.exe
exit /b 0
