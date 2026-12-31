# Changelog

## 1.1.0 — Complete Professional Workforce & Productivity Edition
### Repaired Defects from 1.0.0
- Fixed fractional-second truncation in `Timer::change()` by switching internal accumulation to milliseconds.
- Repaired crash recovery to close orphaned active sessions using persisted `checkpoint_utc` (with fallback including paused/unpaid break durations) and audit logging.
- Replaced synchronous 1-second DB writes in `WM_TIMER` with a dedicated 15-second checkpoint timer.
- Added thread-safe `std::recursive_mutex` guarding and explicit `sqlite3_open_v2` handling in `DB`.
- Hardened CSV formula-injection guard to cover `=`, `+`, `-`, `@`, `\t`, and `\r`.
- Fixed `backup()` to clean up partial destination files on failure and verify SQLite integrity.
- Fixed rolling "Last 24h" calculation with accurate local calendar-day midnight boundary slicing.
- Upgraded `resources/manifest.xml` with `PerMonitorV2` DPI awareness and Common Controls v6.
- Added genuine multi-size `resources/app.ico` (16/32/48/64/256) and `VS_VERSION_INFO` 1.1.0.0.
- Expanded `BUILD.bat`, `CHECK_REQUIREMENTS.bat`, `TEST.bat`, `CLEAN.bat`, and `RUN.bat` to support all 22 modules, spaces in paths, optional bundled SQLite amalgamation, and full logging.

### Added Modules & Features
- Modular architecture: 22 `.cpp` source files in `src/` and 12 headers in `include/`.
- Non-destructive SQLite schema migration v1 -> v2 preserving all v1.0.0 records.
- Complete CRUD, search, archive/restore, favorites, and deletion protection for Employees, Clients, Projects, and Tasks.
- Compensation history, multi-currency minor-unit earnings (USD/PHP/EUR/GBP/AUD/CAD/SGD/JPY), overtime multipliers, salary types (hourly/daily/weekly/monthly/fixed), manual FX rates, and payroll periods.
- Overlap detection, duplicate session detection, manual entries, split & merge with audit trail, approval workflow, session templates, and CSV import with preview.
- Idle detection (`GetLastInputInfo`), consent-based application activity monitor, and consent-based screenshot capture (all monitoring disabled by default).
- Work schedules, overnight shifts, clock-in/out attendance, late/early detection, holidays, work streaks, and DST-aware timezone clocks.
- Reporting & analytics (summary, client earnings, project profitability, task completion, overtime, attendance, activity, idle, EOD summary), custom report templates, and CSV/JSON/TXT/HTML exports.
- Invoice generation from billable sessions, custom numbering, payments, overdue status tracking, and printable HTML invoices.
- System tray context menu, always-on-top draggable floating timer widget, global hotkeys with conflict detection, Pomodoro focus timer, notifications with cooldown deduplication, light/dark themes, portable mode, and Privacy Control Center.
- Database Health Dashboard, Storage Management Center, rotating diagnostic logs, settings JSON export/import, and backup retention/restore with pre-restore safety backups.

## 1.0.0 — Partial Source Snapshot
Initial native GUI, SQLite storage, basic session controls, exports, and backup.
