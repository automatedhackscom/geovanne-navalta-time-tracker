@echo off
setlocal
cd /d "%~dp0"

echo ============================================================
echo   Geo Time Tracker v1.1.0 - Building Windows x64 Executable
echo ============================================================

call "%~dp0CHECK_REQUIREMENTS.bat" || exit /b 1

set "BIN="
if exist "D:\msys64\ucrt64\bin\g++.exe" set "BIN=D:\msys64\ucrt64\bin"
if not defined BIN if exist "C:\msys64\ucrt64\bin\g++.exe" set "BIN=C:\msys64\ucrt64\bin"
if defined BIN set "PATH=%BIN%;%PATH%"

if not exist "%~dp0build" mkdir "%~dp0build"
if not exist "%~dp0dist" mkdir "%~dp0dist"

set "LOG=%~dp0build\build.log"
echo Build started %DATE% %TIME% > "%LOG%"

echo [1/3] Compiling Windows resources (resources\app.rc)...
windres "resources\app.rc" -O coff -o "build\app.o" >> "%LOG%" 2>&1
if errorlevel 1 goto fail

set "SQLITE_SRC="
set "SQLITE_LIB=-lsqlite3"
set "SQLITE_INC="
if exist "third_party\sqlite\sqlite3.c" (
    echo [1b/3] Compiling bundled SQLite amalgamation...
    gcc -O2 -c "third_party\sqlite\sqlite3.c" -o "build\sqlite3.o" >> "%LOG%" 2>&1
    if errorlevel 1 goto fail
    set "SQLITE_SRC=build\sqlite3.o"
    set "SQLITE_LIB="
    set "SQLITE_INC=-Ithird_party\sqlite"
)

echo [2/3] Compiling C++17 modules and linking dist\GeoTimeTracker.exe...
g++ -std=c++17 -O2 -Wall -Wextra -municode -mwindows -Iinclude %SQLITE_INC% ^
    src\main.cpp ^
    src\application.cpp ^
    src\database.cpp ^
    src\timer.cpp ^
    src\session_manager.cpp ^
    src\employee_manager.cpp ^
    src\client_manager.cpp ^
    src\project_manager.cpp ^
    src\task_manager.cpp ^
    src\activity_monitor.cpp ^
    src\screenshot_manager.cpp ^
    src\earnings.cpp ^
    src\attendance.cpp ^
    src\reports.cpp ^
    src\invoice_manager.cpp ^
    src\notifications.cpp ^
    src\settings.cpp ^
    src\system_tray.cpp ^
    src\floating_timer.cpp ^
    src\backup_manager.cpp ^
    src\diagnostics.cpp ^
    src\ui.cpp ^
    %SQLITE_SRC% "build\app.o" ^
    -o "dist\GeoTimeTracker.exe" ^
    -static %SQLITE_LIB% ^
    -lcomctl32 -lcomdlg32 -lshell32 -luser32 -lgdi32 -lgdiplus -lole32 -ladvapi32 -lwinmm -lpthread >> "%LOG%" 2>&1
if errorlevel 1 goto fail

echo [3/3] Verifying executable...
if not exist "dist\GeoTimeTracker.exe" goto fail

echo.
echo [SUCCESS] Built: %~dp0dist\GeoTimeTracker.exe
echo Build log: %LOG%
exit /b 0

:fail
echo.
echo [FAILED] Build failed. See %LOG% for details:
echo ------------------------------------------------------------
type "%LOG%"
echo ------------------------------------------------------------
exit /b 1
