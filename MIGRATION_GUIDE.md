# Migration Guide: Geo Time Tracker v1.0.0 -> v1.1.0

## Automatic Non-Destructive Database Migration
Geo Time Tracker v1.1.0 is 100% compatible with existing v1.0.0 SQLite databases (`%LOCALAPPDATA%\GeoTimeTracker\tracker.db`).

On first launch, `DB::migrate()` automatically detects `PRAGMA user_version = 1` and performs a single transactional migration to schema version `2`:
- **No existing records are deleted or overwritten.**
- Existing `employees`, `clients`, `projects`, `tasks`, `sessions`, `settings`, and `audit` rows are preserved verbatim.
- New columns are added via `ALTER TABLE ... ADD COLUMN` with safe defaults.
- Existing v1 sessions automatically backfill `checkpoint_utc`, `elapsed_ms`, `paid_ms`, and `break_ms`.
- New v2 tables (`session_segments`, `breaks`, `idle_events`, `screenshots`, `app_activity`, `app_categories`, `app_exclusions`, `compensation_history`, `exchange_rates`, `work_schedules`, `attendance`, `holidays`, `payroll_periods`, `notifications`, `invoices`, `invoice_items`, `invoice_payments`, `session_templates`, `report_templates`, `backups`) and indexes are created with `CREATE TABLE IF NOT EXISTS`.
- Privacy-first default settings are seeded with `INSERT OR IGNORE` (monitoring disabled by default).

## Recommended Upgrade Steps
1. Close Geo Time Tracker v1.0.0 completely (Exit from system tray).
2. Manually copy `%LOCALAPPDATA%\GeoTimeTracker\tracker.db` to a safe backup folder before upgrading.
3. Build v1.1.0 using `BUILD.bat` and launch via `RUN.bat`.
4. Verify your records and check **Backup & Restore -> DB Health** to confirm `Schema Version: 2` and `Integrity Check: ok`.
5. This migration path has been verified by automated test in `tests/core.cpp` against a real v1.0.0-schema SQLite database.
