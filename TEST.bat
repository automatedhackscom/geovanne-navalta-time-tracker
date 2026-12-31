@echo off
setlocal
cd /d "%~dp0"

set "BIN="
if exist "D:\msys64\ucrt64\bin\g++.exe" set "BIN=D:\msys64\ucrt64\bin"
if not defined BIN if exist "C:\msys64\ucrt64\bin\g++.exe" set "BIN=C:\msys64\ucrt64\bin"
if defined BIN set "PATH=%BIN%;%PATH%"

if not exist "build" mkdir "build"

echo Compiling automated core test suite...
g++ -std=c++17 -O2 -Wall -Wextra -Iinclude ^
    tests\core.cpp ^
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
    src\backup_manager.cpp ^
    src\diagnostics.cpp ^
    -static -lsqlite3 -lpthread -o "build\core.exe" || exit /b 1

echo Running automated tests...
"build\core.exe"
exit /b %ERRORLEVEL%
