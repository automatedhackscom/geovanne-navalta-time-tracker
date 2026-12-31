@echo off
setlocal
cd /d "%~dp0"
if not exist "dist\GeoTimeTracker.exe" (
    echo dist\GeoTimeTracker.exe not found.
    choice /M "Build Geo Time Tracker v1.1.0 now"
    if errorlevel 2 exit /b 1
    call "%~dp0BUILD.bat" || exit /b 1
)
start "" "%~dp0dist\GeoTimeTracker.exe" %*
exit /b 0
