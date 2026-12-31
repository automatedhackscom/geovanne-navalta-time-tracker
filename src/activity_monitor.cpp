#include "monitoring.hpp"

#ifdef _WIN32
#include <windows.h>
#include <filesystem>
#endif

namespace geo {

// ---------------- IdleDetector ----------------
I IdleDetector::systemIdleSeconds() const {
#ifdef _WIN32
    LASTINPUTINFO lii{};
    lii.cbSize = sizeof(LASTINPUTINFO);
    if (!GetLastInputInfo(&lii)) return 0;
    DWORD nowTick = GetTickCount();
    DWORD diffMs = nowTick - lii.dwTime;
    return static_cast<I>(diffMs / 1000);
#else
    return 0;
#endif
}

I IdleDetector::recordEvent(const IdleEvent& ev) {
    S sql = "INSERT INTO idle_events(session_id,employee_id,started_utc,ended_utc,"
            "duration_sec,action,created_utc) VALUES(";
    std::vector<S> args;
    if (ev.sessionId > 0) { sql += "?,"; args.push_back(std::to_string(ev.sessionId)); } else sql += "NULL,";
    if (ev.employeeId > 0) { sql += "?,"; args.push_back(std::to_string(ev.employeeId)); } else sql += "NULL,";
    sql += "?,?,?,?,?)";
    args.push_back(std::to_string(ev.startedUtc));
    args.push_back(std::to_string(ev.endedUtc));
    args.push_back(std::to_string(std::max<I>(0, ev.durationSeconds)));
    args.push_back(ev.action.empty() ? "kept" : ev.action);
    args.push_back(std::to_string(utcSeconds()));
    db_.run(sql, args);
    return db_.lastInsertId();
}

void IdleDetector::updateAction(I eventId, const S& action) {
    db_.run("UPDATE idle_events SET action=? WHERE id=?", {action, std::to_string(eventId)});
}

std::vector<IdleEvent> IdleDetector::list(I startUtc, I endUtc, I employeeId) {
    S sql = "SELECT id,COALESCE(session_id,0),COALESCE(employee_id,0),started_utc,"
            "ended_utc,duration_sec,action,created_utc FROM idle_events WHERE 1=1";
    std::vector<S> args;
    if (startUtc > 0) { sql += " AND started_utc>=?"; args.push_back(std::to_string(startUtc)); }
    if (endUtc > 0) { sql += " AND started_utc<=?"; args.push_back(std::to_string(endUtc)); }
    if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
    sql += " ORDER BY started_utc DESC LIMIT 500";
    std::vector<IdleEvent> out;
    for (const auto& r : db_.query(sql, args)) {
        IdleEvent e;
        e.id = parseLongSafe(r[0]);
        e.sessionId = parseLongSafe(r[1]);
        e.employeeId = parseLongSafe(r[2]);
        e.startedUtc = parseLongSafe(r[3]);
        e.endedUtc = parseLongSafe(r[4]);
        e.durationSeconds = parseLongSafe(r[5]);
        e.action = r[6];
        e.createdAt = parseLongSafe(r[7]);
        out.push_back(e);
    }
    return out;
}

I IdleDetector::totalIdleSeconds(I startUtc, I endUtc, I employeeId) {
    S sql = "SELECT COALESCE(SUM(duration_sec),0) FROM idle_events WHERE 1=1";
    std::vector<S> args;
    if (startUtc > 0) { sql += " AND started_utc>=?"; args.push_back(std::to_string(startUtc)); }
    if (endUtc > 0) { sql += " AND started_utc<=?"; args.push_back(std::to_string(endUtc)); }
    if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
    auto r = db_.query(sql, args);
    return r.empty() ? 0 : parseLongSafe(r[0][0]);
}

// ---------------- ActivityMonitor ----------------
bool ActivityMonitor::isConsented() const {
    auto r = db_.query("SELECT value FROM settings WHERE key='activity_consent' LIMIT 1");
    return !r.empty() && r[0][0] == "1";
}

void ActivityMonitor::setConsent(bool consented) {
    db_.run("INSERT OR REPLACE INTO settings(key,value) VALUES('activity_consent',?)",
            {consented ? "1" : "0"});
    if (!consented) {
        setEnabled(false);
    }
    db_.audit("PRIVACY", "activity_consent", 0, "", consented ? "granted" : "revoked");
}

bool ActivityMonitor::isEnabled() const {
    if (!isConsented()) return false;
    auto r = db_.query("SELECT value FROM settings WHERE key='activity_enabled' LIMIT 1");
    return !r.empty() && r[0][0] == "1";
}

void ActivityMonitor::setEnabled(bool enabled) {
    if (enabled && !isConsented()) {
        throw std::runtime_error("Explicit employee consent is required before enabling application activity monitoring.");
    }
    db_.run("INSERT OR REPLACE INTO settings(key,value) VALUES('activity_enabled',?)",
            {enabled ? "1" : "0"});
}

void ActivityMonitor::setAppCategory(const S& executableName, const S& category) {
    S exe = toLower(trim(executableName));
    if (exe.empty()) return;
    S cat = toLower(trim(category));
    if (cat != "productive" && cat != "neutral" && cat != "unproductive") cat = "neutral";
    db_.run("INSERT OR REPLACE INTO app_categories(executable_name,category) VALUES(?,?)", {exe, cat});
}

S ActivityMonitor::getAppCategory(const S& executableName) const {
    auto r = db_.query("SELECT category FROM app_categories WHERE executable_name=? LIMIT 1",
                       {toLower(trim(executableName))});
    return r.empty() ? "neutral" : r[0][0];
}

void ActivityMonitor::addExclusion(const S& executableName) {
    S exe = toLower(trim(executableName));
    if (!exe.empty()) {
        db_.run("INSERT OR IGNORE INTO app_exclusions(executable_name) VALUES(?)", {exe});
    }
}

void ActivityMonitor::removeExclusion(const S& executableName) {
    db_.run("DELETE FROM app_exclusions WHERE executable_name=?", {toLower(trim(executableName))});
}

bool ActivityMonitor::isExcluded(const S& executableName) const {
    return !db_.query("SELECT 1 FROM app_exclusions WHERE executable_name=? LIMIT 1",
                      {toLower(trim(executableName))}).empty();
}

std::vector<S> ActivityMonitor::listExclusions() const {
    std::vector<S> out;
    for (const auto& r : db_.query("SELECT executable_name FROM app_exclusions ORDER BY executable_name")) {
        out.push_back(r[0]);
    }
    return out;
}

S ActivityMonitor::detectForegroundExecutable() const {
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    if (!fg) return "";
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    if (!pid) return "";
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return "";
    wchar_t pathBuf[1024];
    DWORD sz = 1024;
    S exe;
    if (QueryFullProcessImageNameW(proc, 0, pathBuf, &sz)) {
        std::filesystem::path p(pathBuf);
        std::wstring fn = p.filename().wstring();
        int n = WideCharToMultiByte(CP_UTF8, 0, fn.data(), static_cast<int>(fn.size()), nullptr, 0, nullptr, nullptr);
        if (n > 0) {
            exe.resize(n);
            WideCharToMultiByte(CP_UTF8, 0, fn.data(), static_cast<int>(fn.size()), exe.data(), n, nullptr, nullptr);
        }
    }
    CloseHandle(proc);
    return exe;
#else
    return "";
#endif
}

void ActivityMonitor::pollTick(I sessionId, I employeeId, bool sessionActive, I intervalSeconds) {
    if (!sessionActive || !isEnabled() || intervalSeconds <= 0) {
        lastExe_.clear();
        return;
    }
    S exe = detectForegroundExecutable();
    if (exe.empty() || isExcluded(exe)) return;
    AppActivityRecord rec;
    rec.sessionId = sessionId;
    rec.employeeId = employeeId;
    rec.executableName = exe;
    rec.category = getAppCategory(exe);
    rec.startedUtc = utcSeconds();
    rec.durationSeconds = intervalSeconds;
    recordActivity(rec);
    lastExe_ = exe;
    lastSampleUtc_ = rec.startedUtc;
}

I ActivityMonitor::recordActivity(const AppActivityRecord& rec) {
    if (!isConsented()) return 0; // Hard consent guard
    if (isExcluded(rec.executableName)) return 0;
    S sql = "INSERT INTO app_activity(session_id,employee_id,executable_name,category,"
            "started_utc,duration_sec) VALUES(";
    std::vector<S> args;
    if (rec.sessionId > 0) { sql += "?,"; args.push_back(std::to_string(rec.sessionId)); } else sql += "NULL,";
    if (rec.employeeId > 0) { sql += "?,"; args.push_back(std::to_string(rec.employeeId)); } else sql += "NULL,";
    sql += "?,?,?,?)";
    args.push_back(toLower(trim(rec.executableName)));
    args.push_back(rec.category.empty() ? getAppCategory(rec.executableName) : rec.category);
    args.push_back(std::to_string(rec.startedUtc));
    args.push_back(std::to_string(std::max<I>(0, rec.durationSeconds)));
    db_.run(sql, args);
    return db_.lastInsertId();
}

std::vector<AppActivityRecord> ActivityMonitor::list(I startUtc, I endUtc, I employeeId) {
    S sql = "SELECT id,COALESCE(session_id,0),COALESCE(employee_id,0),executable_name,"
            "category,started_utc,duration_sec FROM app_activity WHERE 1=1";
    std::vector<S> args;
    if (startUtc > 0) { sql += " AND started_utc>=?"; args.push_back(std::to_string(startUtc)); }
    if (endUtc > 0) { sql += " AND started_utc<=?"; args.push_back(std::to_string(endUtc)); }
    if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
    sql += " ORDER BY started_utc DESC LIMIT 500";
    std::vector<AppActivityRecord> out;
    for (const auto& r : db_.query(sql, args)) {
        AppActivityRecord a;
        a.id = parseLongSafe(r[0]);
        a.sessionId = parseLongSafe(r[1]);
        a.employeeId = parseLongSafe(r[2]);
        a.executableName = r[3];
        a.category = r[4];
        a.startedUtc = parseLongSafe(r[5]);
        a.durationSeconds = parseLongSafe(r[6]);
        out.push_back(a);
    }
    return out;
}

std::vector<std::pair<S, I>> ActivityMonitor::summarizeByApp(I startUtc, I endUtc, I employeeId) {
    S sql = "SELECT executable_name, SUM(duration_sec) FROM app_activity WHERE 1=1";
    std::vector<S> args;
    if (startUtc > 0) { sql += " AND started_utc>=?"; args.push_back(std::to_string(startUtc)); }
    if (endUtc > 0) { sql += " AND started_utc<=?"; args.push_back(std::to_string(endUtc)); }
    if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
    sql += " GROUP BY executable_name ORDER BY SUM(duration_sec) DESC";
    std::vector<std::pair<S, I>> out;
    for (const auto& r : db_.query(sql, args)) out.emplace_back(r[0], parseLongSafe(r[1]));
    return out;
}

std::vector<std::pair<S, I>> ActivityMonitor::summarizeByCategory(I startUtc, I endUtc, I employeeId) {
    S sql = "SELECT category, SUM(duration_sec) FROM app_activity WHERE 1=1";
    std::vector<S> args;
    if (startUtc > 0) { sql += " AND started_utc>=?"; args.push_back(std::to_string(startUtc)); }
    if (endUtc > 0) { sql += " AND started_utc<=?"; args.push_back(std::to_string(endUtc)); }
    if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
    sql += " GROUP BY category ORDER BY SUM(duration_sec) DESC";
    std::vector<std::pair<S, I>> out;
    for (const auto& r : db_.query(sql, args)) out.emplace_back(r[0], parseLongSafe(r[1]));
    return out;
}

} // namespace geo
