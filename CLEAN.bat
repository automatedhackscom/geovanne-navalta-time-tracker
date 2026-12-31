@echo off
setlocal
cd /d "%~dp0"
echo Cleaning generated build artifacts (employee records and application data are NEVER touched)...
if exist "build\*.o" del /q "build\*.o"
if exist "build\*.log" del /q "build\*.log"
if exist "build\core.exe" del /q "build\core.exe"
if exist "dist\GeoTimeTracker.exe" del /q "dist\GeoTimeTracker.exe"
echo Clean complete.
exit /b 0
