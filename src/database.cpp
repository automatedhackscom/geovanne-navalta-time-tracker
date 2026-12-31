#include "core.hpp"
#include "database.hpp"
#include <filesystem>
#include <memory>

namespace fs = std::filesystem;

namespace geo {

bool tableExists(DB& db, const S& table) {
    auto r = db.query("SELECT 1 FROM sqlite_master WHERE type='table' AND name=? LIMIT 1", {table});
    return !r.empty();
}

bool columnExists(DB& db, const S& table, const S& column) {
    // Table names are internal constants only
    auto rows = db.query("PRAGMA table_info(" + table + ")");
    for (const auto& row : rows) {
        if (row.size() > 1 && row[1] == column) return true;
    }
    return false;
}

static void addColumnIfMissing(DB& db, const S& table, const S& col, const S& ddlDef) {
    if (!columnExists(db, table, col)) {
        db.exec("ALTER TABLE " + table + " ADD COLUMN " + col + " " + ddlDef);
    }
}

DatabaseHealth inspectDatabaseHealth(DB& db) {
    DatabaseHealth h;
    h.path = db.dbPath;
    if (db.dbPath != ":memory:") {
        std::error_code ec;
        auto sz = fs::file_size(fs::path(db.dbPath), ec);
        if (!ec) h.fileSizeBytes = static_cast<I>(sz);
    }
    h.schemaVersion = db.schemaVersion();
    h.integrityStatus = db.integrityCheck();
    auto countOf = [&](const S& tbl) -> I {
        auto r = db.query("SELECT COUNT(*) FROM " + tbl);
        return r.empty() ? 0 : parseLongSafe(r[0][0]);
    };
    h.totalSessions = countOf("sessions");
    h.totalEmployees = countOf("employees");
    h.totalClients = countOf("clients");
    h.totalProjects = countOf("projects");
    h.totalTasks = countOf("tasks");
    if (tableExists(db, "backups")) {
        h.totalBackups = countOf("backups");
        auto r = db.query("SELECT COALESCE(MAX(created_utc),0) FROM backups");
        if (!r.empty()) h.lastBackupUtc = parseLongSafe(r[0][0]);
    }
    return h;
}

} // namespace geo

DB::DB(const S& path) : dbPath(path) {
    int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
    if (sqlite3_open_v2(path.c_str(), &p, flags, nullptr) != SQLITE_OK) {
        S e = p ? sqlite3_errmsg(p) : "Failed to open SQLite database";
        if (p) sqlite3_close(p);
        p = nullptr;
        throw std::runtime_error("SQLite open error: " + e);
    }
    try {
        sqlite3_busy_timeout(p, 5000);
        exec("PRAGMA foreign_keys=ON;");
        if (path != ":memory:") {
            exec("PRAGMA journal_mode=WAL;");
            exec("PRAGMA synchronous=NORMAL;");
        }
        migrate();
    } catch (...) {
        sqlite3_close(p);
        p = nullptr;
        throw;
    }
}

DB::~DB() {
    std::lock_guard<std::recursive_mutex> lock(mtx);
    if (p) {
        sqlite3_close(p);
        p = nullptr;
    }
}

void DB::exec(const S& sql) {
    std::lock_guard<std::recursive_mutex> lock(mtx);
    char* err = nullptr;
    if (sqlite3_exec(p, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
        S msg = err ? err : sqlite3_errmsg(p);
        if (err) sqlite3_free(err);
        throw std::runtime_error("SQL error: " + msg);
    }
}

std::vector<std::vector<S>> DB::query(const S& sql, const std::vector<S>& args) {
    std::lock_guard<std::recursive_mutex> lock(mtx);
    sqlite3_stmt* raw = nullptr;
    if (sqlite3_prepare_v2(p, sql.c_str(), -1, &raw, nullptr) != SQLITE_OK) {
        throw std::runtime_error(S("SQL prepare error: ") + sqlite3_errmsg(p));
    }
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> st(raw, sqlite3_finalize);
    int paramCount = sqlite3_bind_parameter_count(raw);
    if (paramCount != static_cast<int>(args.size())) {
        throw std::runtime_error("SQL parameter count mismatch");
    }
    for (size_t i = 0; i < args.size(); ++i) {
        if (sqlite3_bind_text(raw, static_cast<int>(i + 1), args[i].c_str(),
                              static_cast<int>(args[i].size()), SQLITE_TRANSIENT) != SQLITE_OK) {
            throw std::runtime_error("SQL bind failed");
        }
    }
    std::vector<std::vector<S>> out;
    int rc = SQLITE_OK;
    int cols = sqlite3_column_count(raw);
    while ((rc = sqlite3_step(raw)) == SQLITE_ROW) {
        std::vector<S> row;
        row.reserve(cols);
        for (int i = 0; i < cols; ++i) {
            const unsigned char* t = sqlite3_column_text(raw, i);
            row.emplace_back(t ? reinterpret_cast<const char*>(t) : "");
        }
        out.push_back(std::move(row));
    }
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(S("SQL step error: ") + sqlite3_errmsg(p));
    }
    return out;
}

void DB::run(const S& sql, const std::vector<S>& args) {
    (void)query(sql, args);
}

I DB::lastInsertId() const {
    std::lock_guard<std::recursive_mutex> lock(mtx);
    return static_cast<I>(sqlite3_last_insert_rowid(p));
}

I DB::changes() const {
    std::lock_guard<std::recursive_mutex> lock(mtx);
    return static_cast<I>(sqlite3_changes(p));
}

void DB::beginImmediate() {
    exec("BEGIN IMMEDIATE;");
}

void DB::commit() {
    exec("COMMIT;");
}

void DB::rollback() noexcept {
    try {
        std::lock_guard<std::recursive_mutex> lock(mtx);
        if (p) sqlite3_exec(p, "ROLLBACK;", nullptr, nullptr, nullptr);
    } catch (...) {}
}

S DB::integrityCheck() {
    auto r = query("PRAGMA integrity_check;");
    if (r.empty() || r[0].empty()) return "error";
    return r[0][0];
}

int DB::schemaVersion() {
    auto r = query("PRAGMA user_version;");
    if (r.empty() || r[0].empty()) return 0;
    return static_cast<int>(geo::parseLongSafe(r[0][0]));
}

void DB::audit(const S& action, const S& entityType, I entityId,
               const S& oldVal, const S& newVal, const S& detail) {
    try {
        S full = detail.empty() ? (action + " " + entityType + " #" + std::to_string(entityId)) : detail;
        run("INSERT INTO audit(stamp, detail, action, entity_type, entity_id, old_value, new_value) "
            "VALUES(?,?,?,?,?,?,?)",
            {std::to_string(geo::utcSeconds()), full, action, entityType,
             std::to_string(entityId), oldVal, newVal});
    } catch (...) {
        // Audit logging must not break primary operations in edge cases
    }
}

void DB::migrate() {
    std::lock_guard<std::recursive_mutex> lock(mtx);
    // Ensure base v1 tables exist identically to Geo Time Tracker 1.0.0
    exec("CREATE TABLE IF NOT EXISTS migrations(version INTEGER PRIMARY KEY);");
    int ver = schemaVersion();

    if (ver < 1) {
        beginImmediate();
        try {
            exec(R"SQL(
CREATE TABLE IF NOT EXISTS employees(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    email TEXT DEFAULT '',
    rate INTEGER DEFAULT 0,
    currency TEXT DEFAULT 'USD'
);
CREATE TABLE IF NOT EXISTS clients(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS projects(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    client_id INTEGER REFERENCES clients(id)
);
CREATE TABLE IF NOT EXISTS tasks(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    project_id INTEGER REFERENCES projects(id)
);
CREATE TABLE IF NOT EXISTS sessions(
    id INTEGER PRIMARY KEY,
    employee_id INTEGER REFERENCES employees(id),
    project_id INTEGER REFERENCES projects(id),
    task_id INTEGER REFERENCES tasks(id),
    started INTEGER NOT NULL,
    ended INTEGER,
    seconds INTEGER DEFAULT 0,
    paid INTEGER DEFAULT 0,
    breaks INTEGER DEFAULT 0,
    notes TEXT DEFAULT '',
    rate INTEGER DEFAULT 0,
    currency TEXT DEFAULT 'USD'
);
CREATE UNIQUE INDEX IF NOT EXISTS one_active ON sessions((1)) WHERE ended IS NULL;
CREATE TABLE IF NOT EXISTS settings(
    key TEXT PRIMARY KEY,
    value TEXT
);
CREATE TABLE IF NOT EXISTS audit(
    id INTEGER PRIMARY KEY,
    stamp INTEGER,
    detail TEXT
);
INSERT OR IGNORE INTO migrations(version) VALUES(1);
PRAGMA user_version=1;
)SQL");
            commit();
            ver = 1;
        } catch (...) {
            rollback();
            throw;
        }
    }

    if (ver < 2) {
        // Non-destructive migration from v1 -> v2 preserving ALL existing data
        beginImmediate();
        try {
            // Extend employees
            geo::addColumnIfMissing(*this, "employees", "employee_code", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "employees", "job_title", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "employees", "company", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "employees", "employment_type", "TEXT DEFAULT 'Hourly'");
            geo::addColumnIfMissing(*this, "employees", "profile_image", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "employees", "salary_type", "TEXT DEFAULT 'hourly'");
            geo::addColumnIfMissing(*this, "employees", "overtime_multiplier", "REAL DEFAULT 1.5");
            geo::addColumnIfMissing(*this, "employees", "employee_tz", "TEXT DEFAULT 'Asia/Manila'");
            geo::addColumnIfMissing(*this, "employees", "employer_tz", "TEXT DEFAULT 'UTC'");
            geo::addColumnIfMissing(*this, "employees", "daily_target_sec", "INTEGER DEFAULT 28800");
            geo::addColumnIfMissing(*this, "employees", "weekly_target_sec", "INTEGER DEFAULT 144000");
            geo::addColumnIfMissing(*this, "employees", "schedule_summary", "TEXT DEFAULT 'Mon-Fri 09:00-17:00'");
            geo::addColumnIfMissing(*this, "employees", "notes", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "employees", "archived", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "employees", "created_at", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "employees", "updated_at", "INTEGER DEFAULT 0");

            // Extend clients
            geo::addColumnIfMissing(*this, "clients", "contact_person", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "clients", "email", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "clients", "phone", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "clients", "address", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "clients", "currency", "TEXT DEFAULT 'USD'");
            geo::addColumnIfMissing(*this, "clients", "default_rate", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "clients", "notes", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "clients", "archived", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "clients", "created_at", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "clients", "updated_at", "INTEGER DEFAULT 0");

            // Extend projects
            geo::addColumnIfMissing(*this, "projects", "description", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "projects", "billing_type", "TEXT DEFAULT 'hourly'");
            geo::addColumnIfMissing(*this, "projects", "hourly_rate", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "projects", "fixed_price", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "projects", "currency", "TEXT DEFAULT 'USD'");
            geo::addColumnIfMissing(*this, "projects", "estimated_sec", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "projects", "deadline", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "projects", "status", "TEXT DEFAULT 'active'");
            geo::addColumnIfMissing(*this, "projects", "color_hex", "TEXT DEFAULT '#2563EB'");
            geo::addColumnIfMissing(*this, "projects", "billable", "INTEGER DEFAULT 1");
            geo::addColumnIfMissing(*this, "projects", "favorite", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "projects", "budget_alert_pct", "INTEGER DEFAULT 80");
            geo::addColumnIfMissing(*this, "projects", "notes", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "projects", "archived", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "projects", "created_at", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "projects", "updated_at", "INTEGER DEFAULT 0");

            // Extend tasks
            geo::addColumnIfMissing(*this, "tasks", "description", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "tasks", "priority", "TEXT DEFAULT 'medium'");
            geo::addColumnIfMissing(*this, "tasks", "deadline", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "tasks", "estimated_sec", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "tasks", "completed", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "tasks", "favorite", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "tasks", "tags", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "tasks", "archived", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "tasks", "created_at", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "tasks", "updated_at", "INTEGER DEFAULT 0");

            // Extend sessions
            geo::addColumnIfMissing(*this, "sessions", "checkpoint_utc", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "paid_breaks", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "unpaid_breaks", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "paused_sec", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "idle_sec", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "elapsed_ms", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "paid_ms", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "break_ms", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "billable", "INTEGER DEFAULT 1");
            geo::addColumnIfMissing(*this, "sessions", "description", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "sessions", "tags", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "sessions", "status", "TEXT DEFAULT 'stopped'");
            geo::addColumnIfMissing(*this, "sessions", "approval_status", "TEXT DEFAULT 'draft'");
            geo::addColumnIfMissing(*this, "sessions", "is_manual", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "created_at", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "sessions", "updated_at", "INTEGER DEFAULT 0");

            // Extend audit
            geo::addColumnIfMissing(*this, "audit", "action", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "audit", "entity_type", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "audit", "entity_id", "INTEGER DEFAULT 0");
            geo::addColumnIfMissing(*this, "audit", "old_value", "TEXT DEFAULT ''");
            geo::addColumnIfMissing(*this, "audit", "new_value", "TEXT DEFAULT ''");

            // Backfill v1 session checkpoint fields safely without losing records
            exec("UPDATE sessions SET checkpoint_utc=COALESCE(ended, started+seconds) WHERE checkpoint_utc=0;");
            exec("UPDATE sessions SET elapsed_ms=seconds*1000, paid_ms=paid*1000, break_ms=breaks*1000 WHERE elapsed_ms=0 AND seconds>0;");

            // New v2 tables
            exec(R"SQL(
CREATE TABLE IF NOT EXISTS session_segments(
    id INTEGER PRIMARY KEY,
    session_id INTEGER NOT NULL REFERENCES sessions(id) ON DELETE CASCADE,
    state TEXT NOT NULL,
    started_utc INTEGER NOT NULL,
    ended_utc INTEGER,
    duration_sec INTEGER DEFAULT 0,
    billable INTEGER DEFAULT 1
);
CREATE TABLE IF NOT EXISTS breaks(
    id INTEGER PRIMARY KEY,
    session_id INTEGER NOT NULL REFERENCES sessions(id) ON DELETE CASCADE,
    started_utc INTEGER NOT NULL,
    ended_utc INTEGER NOT NULL,
    duration_sec INTEGER NOT NULL,
    paid INTEGER DEFAULT 0
);
CREATE TABLE IF NOT EXISTS idle_events(
    id INTEGER PRIMARY KEY,
    session_id INTEGER REFERENCES sessions(id) ON DELETE SET NULL,
    employee_id INTEGER REFERENCES employees(id) ON DELETE SET NULL,
    started_utc INTEGER NOT NULL,
    ended_utc INTEGER NOT NULL,
    duration_sec INTEGER NOT NULL,
    action TEXT DEFAULT 'kept',
    created_utc INTEGER DEFAULT 0
);
CREATE TABLE IF NOT EXISTS screenshots(
    id INTEGER PRIMARY KEY,
    session_id INTEGER REFERENCES sessions(id) ON DELETE SET NULL,
    employee_id INTEGER REFERENCES employees(id) ON DELETE SET NULL,
    project_id INTEGER REFERENCES projects(id) ON DELETE SET NULL,
    file_path TEXT NOT NULL,
    captured_utc INTEGER NOT NULL,
    file_size_bytes INTEGER DEFAULT 0,
    blurred INTEGER DEFAULT 0,
    monitor_index INTEGER DEFAULT 0
);
CREATE TABLE IF NOT EXISTS app_activity(
    id INTEGER PRIMARY KEY,
    session_id INTEGER REFERENCES sessions(id) ON DELETE SET NULL,
    employee_id INTEGER REFERENCES employees(id) ON DELETE SET NULL,
    executable_name TEXT NOT NULL,
    category TEXT DEFAULT 'neutral',
    started_utc INTEGER NOT NULL,
    duration_sec INTEGER NOT NULL
);
CREATE TABLE IF NOT EXISTS app_categories(
    executable_name TEXT PRIMARY KEY,
    category TEXT NOT NULL DEFAULT 'neutral'
);
CREATE TABLE IF NOT EXISTS app_exclusions(
    executable_name TEXT PRIMARY KEY
);
CREATE TABLE IF NOT EXISTS compensation_history(
    id INTEGER PRIMARY KEY,
    employee_id INTEGER NOT NULL REFERENCES employees(id) ON DELETE CASCADE,
    salary_type TEXT DEFAULT 'hourly',
    rate_minor INTEGER NOT NULL,
    currency TEXT DEFAULT 'USD',
    overtime_multiplier REAL DEFAULT 1.5,
    effective_from_utc INTEGER NOT NULL,
    notes TEXT DEFAULT ''
);
CREATE TABLE IF NOT EXISTS exchange_rates(
    from_currency TEXT NOT NULL,
    to_currency TEXT NOT NULL,
    rate REAL NOT NULL,
    updated_utc INTEGER DEFAULT 0,
    PRIMARY KEY(from_currency, to_currency)
);
CREATE TABLE IF NOT EXISTS work_schedules(
    id INTEGER PRIMARY KEY,
    employee_id INTEGER NOT NULL REFERENCES employees(id) ON DELETE CASCADE,
    name TEXT DEFAULT 'Standard',
    work_days TEXT DEFAULT '1,2,3,4,5',
    shift_start TEXT DEFAULT '09:00',
    shift_end TEXT DEFAULT '17:00',
    overnight INTEGER DEFAULT 0,
    flexible INTEGER DEFAULT 0,
    scheduled_break_min INTEGER DEFAULT 60,
    daily_target_sec INTEGER DEFAULT 28800,
    weekly_target_sec INTEGER DEFAULT 144000,
    timezone TEXT DEFAULT 'Asia/Manila'
);
CREATE TABLE IF NOT EXISTS attendance(
    id INTEGER PRIMARY KEY,
    employee_id INTEGER NOT NULL REFERENCES employees(id) ON DELETE CASCADE,
    work_date TEXT NOT NULL,
    clock_in_utc INTEGER DEFAULT 0,
    clock_out_utc INTEGER DEFAULT 0,
    worked_sec INTEGER DEFAULT 0,
    late_min INTEGER DEFAULT 0,
    early_out_min INTEGER DEFAULT 0,
    status TEXT DEFAULT 'present',
    notes TEXT DEFAULT ''
);
CREATE TABLE IF NOT EXISTS holidays(
    id INTEGER PRIMARY KEY,
    holiday_date TEXT NOT NULL UNIQUE,
    name TEXT NOT NULL,
    is_day_off INTEGER DEFAULT 1
);
CREATE TABLE IF NOT EXISTS payroll_periods(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    period_type TEXT DEFAULT 'biweekly',
    start_date TEXT NOT NULL,
    end_date TEXT NOT NULL,
    status TEXT DEFAULT 'open'
);
CREATE TABLE IF NOT EXISTS notifications(
    id INTEGER PRIMARY KEY,
    created_utc INTEGER NOT NULL,
    category TEXT NOT NULL,
    title TEXT NOT NULL,
    message TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS invoices(
    id INTEGER PRIMARY KEY,
    invoice_number TEXT NOT NULL UNIQUE,
    client_id INTEGER REFERENCES clients(id),
    employee_id INTEGER REFERENCES employees(id),
    issue_date TEXT NOT NULL,
    due_date TEXT NOT NULL,
    currency TEXT DEFAULT 'USD',
    subtotal_minor INTEGER DEFAULT 0,
    tax_minor INTEGER DEFAULT 0,
    discount_minor INTEGER DEFAULT 0,
    total_minor INTEGER DEFAULT 0,
    paid_minor INTEGER DEFAULT 0,
    status TEXT DEFAULT 'unpaid',
    notes TEXT DEFAULT ''
);
CREATE TABLE IF NOT EXISTS invoice_items(
    id INTEGER PRIMARY KEY,
    invoice_id INTEGER NOT NULL REFERENCES invoices(id) ON DELETE CASCADE,
    session_id INTEGER REFERENCES sessions(id) ON DELETE SET NULL,
    description TEXT NOT NULL,
    quantity_hours REAL DEFAULT 0,
    unit_rate_minor INTEGER DEFAULT 0,
    amount_minor INTEGER DEFAULT 0
);
CREATE TABLE IF NOT EXISTS invoice_payments(
    id INTEGER PRIMARY KEY,
    invoice_id INTEGER NOT NULL REFERENCES invoices(id) ON DELETE CASCADE,
    paid_utc INTEGER NOT NULL,
    amount_minor INTEGER NOT NULL,
    method TEXT DEFAULT '',
    reference TEXT DEFAULT '',
    notes TEXT DEFAULT ''
);
CREATE TABLE IF NOT EXISTS session_templates(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    employee_id INTEGER REFERENCES employees(id) ON DELETE SET NULL,
    project_id INTEGER REFERENCES projects(id) ON DELETE SET NULL,
    task_id INTEGER REFERENCES tasks(id) ON DELETE SET NULL,
    billable INTEGER DEFAULT 1,
    notes TEXT DEFAULT '',
    tags TEXT DEFAULT ''
);
CREATE TABLE IF NOT EXISTS report_templates(
    id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    report_type TEXT DEFAULT 'summary',
    date_range TEXT DEFAULT 'weekly',
    columns TEXT DEFAULT '',
    format TEXT DEFAULT 'csv',
    employee_id INTEGER DEFAULT 0,
    client_id INTEGER DEFAULT 0,
    project_id INTEGER DEFAULT 0
);
CREATE TABLE IF NOT EXISTS backups(
    id INTEGER PRIMARY KEY,
    file_path TEXT NOT NULL,
    created_utc INTEGER NOT NULL,
    size_bytes INTEGER DEFAULT 0,
    backup_type TEXT DEFAULT 'manual',
    integrity_status TEXT DEFAULT 'ok'
);

-- Indexes for fast queries & reporting
CREATE INDEX IF NOT EXISTS idx_sessions_started ON sessions(started);
CREATE INDEX IF NOT EXISTS idx_sessions_employee ON sessions(employee_id);
CREATE INDEX IF NOT EXISTS idx_sessions_project ON sessions(project_id);
CREATE INDEX IF NOT EXISTS idx_sessions_task ON sessions(task_id);
CREATE INDEX IF NOT EXISTS idx_segments_session ON session_segments(session_id);
CREATE INDEX IF NOT EXISTS idx_idle_started ON idle_events(started_utc);
CREATE INDEX IF NOT EXISTS idx_activity_started ON app_activity(started_utc);
CREATE INDEX IF NOT EXISTS idx_screenshots_captured ON screenshots(captured_utc);
CREATE INDEX IF NOT EXISTS idx_attendance_emp_date ON attendance(employee_id, work_date);
CREATE INDEX IF NOT EXISTS idx_comp_emp_eff ON compensation_history(employee_id, effective_from_utc);

-- Default safe privacy-first settings (monitoring DISABLED by default)
INSERT OR IGNORE INTO settings(key, value) VALUES('theme', 'light');
INSERT OR IGNORE INTO settings(key, value) VALUES('minimize_to_tray', '1');
INSERT OR IGNORE INTO settings(key, value) VALUES('idle_enabled', '1');
INSERT OR IGNORE INTO settings(key, value) VALUES('idle_threshold_sec', '300');
INSERT OR IGNORE INTO settings(key, value) VALUES('idle_auto_pause', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('activity_consent', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('activity_enabled', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_consent', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_enabled', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_interval_sec', '600');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_quality', '75');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_blur', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_retention_days', '30');
INSERT OR IGNORE INTO settings(key, value) VALUES('screenshot_storage_mb', '500');
INSERT OR IGNORE INTO settings(key, value) VALUES('paid_breaks_billable', '1');
INSERT OR IGNORE INTO settings(key, value) VALUES('first_day_of_week', '1');
INSERT OR IGNORE INTO settings(key, value) VALUES('auto_backup_enabled', '1');
INSERT OR IGNORE INTO settings(key, value) VALUES('auto_backup_hours', '24');
INSERT OR IGNORE INTO settings(key, value) VALUES('backup_keep_count', '14');
INSERT OR IGNORE INTO settings(key, value) VALUES('windows_autostart', '0');
INSERT OR IGNORE INTO settings(key, value) VALUES('invoice_prefix', 'INV-');
INSERT OR IGNORE INTO settings(key, value) VALUES('primary_timezone', 'Asia/Manila');
INSERT OR IGNORE INTO settings(key, value) VALUES('secondary_timezone', 'UTC');
INSERT OR IGNORE INTO settings(key, value) VALUES('default_currency', 'USD');

-- Seed sensible default app categories (only used if user consents to activity monitor)
INSERT OR IGNORE INTO app_categories(executable_name, category) VALUES('code.exe', 'productive');
INSERT OR IGNORE INTO app_categories(executable_name, category) VALUES('devenv.exe', 'productive');
INSERT OR IGNORE INTO app_categories(executable_name, category) VALUES('winword.exe', 'productive');
INSERT OR IGNORE INTO app_categories(executable_name, category) VALUES('excel.exe', 'productive');
INSERT OR IGNORE INTO app_categories(executable_name, category) VALUES('windowsterminal.exe', 'productive');
INSERT OR IGNORE INTO app_categories(executable_name, category) VALUES('geotimetracker.exe', 'productive');

-- Seed baseline manual exchange rates (clearly labeled as manual/user-editable)
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'PHP', 56.0, 0);
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'EUR', 0.92, 0);
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'GBP', 0.79, 0);
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'AUD', 1.52, 0);
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'CAD', 1.36, 0);
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'SGD', 1.34, 0);
INSERT OR IGNORE INTO exchange_rates(from_currency, to_currency, rate, updated_utc) VALUES('USD', 'JPY', 150.0, 0);

INSERT OR IGNORE INTO migrations(version) VALUES(2);
PRAGMA user_version=2;
)SQL");
            commit();
        } catch (...) {
            rollback();
            throw;
        }
    }
}
