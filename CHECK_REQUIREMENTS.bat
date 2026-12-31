@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

echo ============================================================
echo   Geo Time Tracker v1.1.0 - Build Requirements Check
echo ============================================================

set "BIN="
if exist "D:\msys64\ucrt64\bin\g++.exe" set "BIN=D:\msys64\ucrt64\bin"
if not defined BIN if exist "C:\msys64\ucrt64\bin\g++.exe" set "BIN=C:\msys64\ucrt64\bin"
if defined BIN set "PATH=%BIN%;%PATH%"

where g++ >nul 2>&1
if errorlevel 1 (
    echo [ERROR] g++ compiler not found.
    echo Run INSTALL_DEPENDENCIES.bat for MSYS2 UCRT64 setup instructions.
    exit /b 1
)
echo [OK] Found g++:
g++ --version | findstr /r "." | findstr /n "." | findstr "^1:"

where windres >nul 2>&1
if errorlevel 1 (
    echo [ERROR] windres not found (install mingw-w64-ucrt-x86_64-binutils).
    exit /b 1
)
echo [OK] Found windres.

g++ -dumpmachine | findstr /i "x86_64-w64-mingw32" >nul
if errorlevel 1 (
    echo [WARN] Compiler target is not x86_64-w64-mingw32. Windows x64 build may fail.
) else (
    echo [OK] Target architecture: x86_64-w64-mingw32
)

if exist "third_party\sqlite\sqlite3.c" (
    echo [OK] Bundled SQLite amalgamation detected in third_party\sqlite\
) else (
    echo [INFO] Checking MSYS2 SQLite3 header/library...
    if defined BIN if exist "%BIN%\..\include\sqlite3.h" (
        echo [OK] Found sqlite3.h in %BIN%\..\include\
    ) else (
        echo [INFO] sqlite3.h will be resolved from compiler include paths during build.
    )
)

echo [OK] Requirements check completed.
exit /b 0
