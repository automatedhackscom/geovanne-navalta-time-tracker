# Geo Time Tracker v1.1.0
**Complete Professional Workforce & Productivity Edition**  
Developer: Geovanne Navalta  
Target OS: Windows 10 & Windows 11 x64  
Architecture: Native Win32 C++17 / SQLite (Local-First, Offline, Zero External Accounts)

## Overview
Geo Time Tracker v1.1.0 completes and repairs the v1.0.0 partial source snapshot into a modular 22-source-file native Windows desktop application for remote employees, freelancers, programmers, virtual assistants, project managers, and employers.

## Key Capabilities
- **Millisecond-Precision Time Engine**: Monotonic `steady_clock` measurement, UTC timestamps, start/pause/resume/stop, paid/unpaid breaks, sleep/resume and clock-jump detection, crash recovery using persisted checkpoints, Pomodoro timer.
- **Full Entity Management**: Employees (with historical compensation rates), Clients, Projects (deadlines, favorites, budget alerts), Tasks (priorities, tags, completion, actual vs estimated), with archive/restore and historical deletion protection.
- **Timesheets & Analytics**: Daily/weekly/monthly/custom calendar-day boundary allocation (overnight/midnight safe), overlap & duplicate prevention, manual entries, split & merge with audit history, local approval workflow (`draft`, `submitted`, `approved`, `rejected`), CSV import with preview & duplicate detection.
- **Multi-Currency Earnings & Invoices**: Hourly, daily, weekly, monthly, and fixed-price calculations; overtime multipliers; bonuses/deductions; integer minor-unit arithmetic for USD, PHP, EUR, GBP, AUD, CAD, SGD, and 0-decimal JPY; manual FX rates; invoice generation from billable sessions with payments, overdue tracking, and printable HTML.
- **Consent-Based Privacy Monitoring**: Optional application activity monitor and screenshot capture **disabled by default**, requiring explicit employee consent, with exclusions, blur option, retention limits, and zero keylogging/clipboard/hidden surveillance.
- **Attendance, Reports & Exports**: Fixed/flexible/overnight schedules, clock-in/out, late/early detection, holidays, work streaks, DST-aware timezone clocks (`Asia/Manila`, `UTC`, US/EU timezones), CSV (OWASP formula-injection hardened), JSON, TXT, printable HTML, EOD summaries, and native printing.
- **Backup, Restore & Diagnostics**: SQLite online backup API, integrity checks, pre-restore safety backups, automatic scheduled backups, retention cleanup, rotating diagnostic logs, storage management center, and portable storage mode (`portable.flag` or `--portable`).

## Build & Run (Windows x64 with MSYS2 UCRT64)
1. Run `INSTALL_DEPENDENCIES.bat` for official MSYS2 UCRT64 installation commands:
   ```bash
   pacman -Syu
   pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sqlite3 mingw-w64-ucrt-x86_64-binutils
   ```
2. Verify tools: `CHECK_REQUIREMENTS.bat`
3. Run automated core tests: `TEST.bat`
4. Build Windows executable: `BUILD.bat` -> outputs `dist\GeoTimeTracker.exe` (log at `build\build.log`)
5. Launch: `RUN.bat` (or `RUN.bat --portable` for portable data storage next to the exe)

## Data Location
- Default: `%LOCALAPPDATA%\GeoTimeTracker\` (`tracker.db`, `backups\`, `screenshots\`, `exports\`, `logs\`)
- Portable Mode: create an empty `portable.flag` beside `GeoTimeTracker.exe` or pass `--portable`.

## Honest Build Note
This release package was built and verified on a Linux x64 sandbox (GCC 12.2.0 + SQLite 3.40.1). No Windows-targeting cross-compiler (`x86_64-w64-mingw32-g++`) was available in that sandbox, so `dist\GeoTimeTracker.exe` is NOT pre-compiled inside this ZIP. See `VERIFICATION_REPORT.txt` for exact PASS / NOT TESTED details.
