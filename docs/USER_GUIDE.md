# Geo Time Tracker v1.1.0 — User Guide

## Getting Started
1. Build the executable on Windows 10/11 x64 using `BUILD.bat` (see `INSTALL_DEPENDENCIES.bat` if MSYS2 UCRT64 is not yet installed).
2. Run `RUN.bat` to open the dashboard.
3. Add or edit your employee profile under **Employees**, add **Clients**, **Projects**, and **Tasks**.
4. Select your Employee, Project, and Task in the top bar, optionally add notes/tags, and click **Start**.

## Tracking Controls & Shortcuts
- **Start / Pause / Resume / Paid Break / Unpaid Break / Stop**: Available in the main window, system tray menu, and floating timer.
- **Global Hotkeys**:
  - `Ctrl+Alt+S`: Start / Stop tracking
  - `Ctrl+Alt+P`: Pause / Resume tracking
  - `Ctrl+Alt+Q`: Quick Tracking Launcher
  - `Ctrl+Alt+G`: Show / Hide dashboard
- **Pomodoro**: Click **Pomodoro** to start a 25-minute focus cycle with break reminders.
- **Minimize to Tray**: Closing the window hides it to the system tray without stopping your active timer. Right-click the tray icon to control tracking or Exit.

## Privacy & Consent
- **Application Activity Monitor** and **Screenshot Monitoring** are **disabled by default**.
- Neither can be activated without explicit employee consent in **Activity**, **Screenshots**, or **Settings -> Privacy Reset**.
- No keystrokes, passwords, clipboard contents, or covert screenshots are ever collected.

## Backups, Exports & Portable Mode
- Exports support **CSV** (formula-injection protected), **JSON**, **TXT**, and **HTML** (printable).
- Use **Backup & Restore** to create online SQLite backups, check database integrity, restore safely (creates a pre-restore backup automatically), and run retention cleanup.
- Pass `--portable` or place an empty `portable.flag` file beside `GeoTimeTracker.exe` to store all data in `GeoTimeTrackerData\`.
