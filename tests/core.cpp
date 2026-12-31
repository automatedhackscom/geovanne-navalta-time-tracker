#include "core.hpp"
#include "database.hpp"
#include "timer.hpp"
#include "managers.hpp"
#include "monitoring.hpp"
#include "finance.hpp"
#include "attendance.hpp"
#include "reports.hpp"
#include "system_services.hpp"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

namespace fs = std::filesystem;
using namespace geo;

static int g_passed = 0;
static int g_failed = 0;

static void check(bool cond, const char* name) {
    if (cond) {
        std::cout << "[PASS] " << name << "\n";
        g_passed++;
    } else {
        std::cout << "[FAIL] " << name << "\n";
        g_failed++;
    }
}

int main() {
    fs::path tmpDir = fs::temp_directory_path() / ("geo_tt_test_" + std::to_string(utcSeconds()));
    fs::create_directories(tmpDir);

    try {
        // 1. Legacy v1.0.0 database non-destructive migration test
        {
            fs::path v1Path = tmpDir / "legacy_v1.db";
            {
                sqlite3* raw = nullptr;
                assert(sqlite3_open_v2(v1Path.c_str(), &raw, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK);
                const char* v1Sql =
                    "CREATE TABLE employees(id INTEGER PRIMARY KEY,name TEXT NOT NULL,email TEXT DEFAULT '',rate INTEGER DEFAULT 0,currency TEXT DEFAULT 'USD');"
                    "CREATE TABLE clients(id INTEGER PRIMARY KEY,name TEXT NOT NULL);"
                    "CREATE TABLE projects(id INTEGER PRIMARY KEY,name TEXT NOT NULL,client_id INTEGER REFERENCES clients(id));"
                    "CREATE TABLE tasks(id INTEGER PRIMARY KEY,name TEXT NOT NULL,project_id INTEGER REFERENCES projects(id));"
                    "CREATE TABLE sessions(id INTEGER PRIMARY KEY,employee_id INTEGER,project_id INTEGER,task_id INTEGER,started INTEGER NOT NULL,ended INTEGER,seconds INTEGER DEFAULT 0,paid INTEGER DEFAULT 0,breaks INTEGER DEFAULT 0,notes TEXT DEFAULT '',rate INTEGER DEFAULT 0,currency TEXT DEFAULT 'USD');"
                    "CREATE TABLE settings(key TEXT PRIMARY KEY,value TEXT);"
                    "CREATE TABLE audit(id INTEGER PRIMARY KEY,stamp INTEGER,detail TEXT);"
                    "CREATE TABLE migrations(version INTEGER PRIMARY KEY);"
                    "INSERT INTO migrations VALUES(1);"
                    "INSERT INTO employees(id,name,email,rate,currency) VALUES(1,'O''Reilly','o@example.com',2500,'USD');"
                    "INSERT INTO clients(id,name) VALUES(1,'Legacy Corp');"
                    "INSERT INTO projects(id,name,client_id) VALUES(1,'Legacy Proj',1);"
                    "INSERT INTO sessions(id,employee_id,project_id,started,ended,seconds,paid,breaks,notes,rate,currency) "
                    "VALUES(1,1,1,1700000000,1700003600,3600,3600,0,'Historical v1 work',2500,'USD');"
                    "PRAGMA user_version=1;";
                sqlite3_exec(raw, v1Sql, nullptr, nullptr, nullptr);
                sqlite3_close(raw);
            }
            DB migrated(v1Path.string());
            check(migrated.schemaVersion() == 2, "DB migration v1.0.0 -> v2 schema version");
            check(migrated.integrityCheck() == "ok", "DB integrity check after migration");
            auto empRows = migrated.query("SELECT name,rate FROM employees WHERE id=1");
            check(!empRows.empty() && empRows[0][0] == "O'Reilly" && empRows[0][1] == "2500",
                  "DB migration preserves existing employee record verbatim");
            auto sRows = migrated.query("SELECT notes,seconds,elapsed_ms FROM sessions WHERE id=1");
            check(!sRows.empty() && sRows[0][0] == "Historical v1 work" && sRows[0][2] == "3600000",
                  "DB migration preserves session and backfills millisecond field");
        }

        // 2. Timer millisecond precision (fixes v1 fractional-second truncation!)
        {
            Timer t;
            t.paidBreaksCountAsBillable = true;
            t.change(Timer::Working);
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            t.change(Timer::Paused);
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            t.change(Timer::Working);
            std::this_thread::sleep_for(std::chrono::milliseconds(600));
            t.change(Timer::Stopped);
            // Total active ~1200ms -> elapsed() MUST be >= 1s (v1 truncated both 600ms slices to 0!)
            check(t.elapsedMs() >= 1000 && t.elapsed() >= 1,
                  "Timer millisecond precision eliminates fractional-second truncation across transitions");
        }

        // 3. Timer paid & unpaid break policy + idle deduction without double-deduction
        {
            Timer t;
            t.paidBreaksCountAsBillable = false;
            t.restoreFromMs(Timer::Working, 60000, 60000, 0, 0, 0, 0, 0);
            t.change(Timer::PaidBreak);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            t.change(Timer::UnpaidBreak);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            t.change(Timer::Stopped);
            check(t.paidBreakTimeMs() >= 100 && t.unpaidBreakTimeMs() >= 100,
                  "Timer separates paid and unpaid break durations");
            check(t.billableMs() < 60100,
                  "Timer excludes paid break from billable when configured non-billable");
            t.recordIdleMs(10000, true);
            check(t.billableMs() >= 49000 && t.billableMs() <= 51000 && t.idleTimeMs() == 10000,
                  "Timer deducts discarded idle time accurately");
            t.recordIdleMs(999999, true); // Clamp check
            check(t.billableMs() == 0, "Timer prevents negative duration / double deduction");
        }

        // 4. Pomodoro timer lifecycle
        {
            PomodoroTimer p;
            p.focusMinutes = 25;
            p.startFocus();
            check(p.phase == PomodoroTimer::Focus && p.remainingSeconds() > 1400, "Pomodoro focus timer starts");
            p.stop();
            check(p.phase == PomodoroTimer::Idle && p.remainingSeconds() == 0, "Pomodoro timer stops cleanly");
        }

        // 5. Full working DB for entity/session/finance/monitoring/report/backup tests
        fs::path dbPath = tmpDir / "main.db";
        DB db(dbPath.string());
        check(db.integrityCheck() == "ok", "Fresh v2 DB integrity check");

        EmployeeManager em(db);
        ClientManager cm(db);
        ProjectManager pm(db);
        TaskManager tm(db);
        SessionManager sm(db);

        Employee e;
        e.fullName = "Geovanne Navalta";
        e.email = "geo@example.com";
        e.employeeCode = "EMP-01";
        e.jobTitle = "Lead Developer";
        e.rateMinor = 2000; // $20.00/hr
        e.currency = "USD";
        e.employeeTimezone = "Asia/Manila";
        e.employerTimezone = "America/New_York";
        I empId = em.create(e);
        check(empId > 0, "Employee create");

        // Update rate -> verify historical compensation record added
        e.id = empId;
        e.rateMinor = 3000;
        em.update(e);
        check(em.getCompensationHistory(empId).size() == 2,
              "Employee rate change records compensation history entry");

        Client c;
        c.companyName = "Acme Global";
        c.contactPerson = "Jane Doe";
        c.currency = "USD";
        c.defaultRateMinor = 4500;
        I cliId = cm.create(c);
        check(cliId > 0, "Client create");

        Project proj;
        proj.clientId = cliId;
        proj.name = "Geo Time Tracker v1.1";
        proj.hourlyRateMinor = 4000;
        proj.estimatedSeconds = 10 * 3600;
        proj.budgetAlertPercent = 80;
        proj.favorite = true;
        proj.deadline = formatDateLocal(utcSeconds() + 3 * 86400);
        I projId = pm.create(proj);
        check(projId > 0 && pm.listUpcomingDeadlines(7).size() == 1,
              "Project create and upcoming deadline detection");

        Task tsk;
        tsk.projectId = projId;
        tsk.name = "Complete Test Suite";
        tsk.priority = "high";
        tsk.favorite = true;
        tsk.tags = "qa,cpp";
        I taskId = tm.create(tsk);
        check(taskId > 0, "Task create");

        // 6. Duplicate active session prevention
        I sActive = sm.startSession(empId, projId, taskId, true, 4000, "USD", "Initial work", "dev");
        bool dupRejected = false;
        try {
            sm.startSession(empId, projId, taskId, true, 4000, "USD", "Duplicate", "dev");
        } catch (...) {
            dupRejected = true;
        }
        check(dupRejected, "Duplicate active session rejected");

        // 7. Crash recovery using persisted checkpoint
        Timer rt;
        rt.restoreFromMs(Timer::Working, 7200 * 1000, 7200 * 1000, 0, 0, 0, 0, 0);
        I startRec = utcSeconds() - 7500;
        db.run("UPDATE sessions SET started=? WHERE id=?", {std::to_string(startRec), std::to_string(sActive)});
        I cpUtc = startRec + 7300;
        sm.checkpoint(sActive, rt, cpUtc);
        std::vector<S> recSum;
        int recovered = sm.recoverOrphanedSessions(&recSum);
        WorkSession recWs = sm.getById(sActive);
        check(recovered == 1 && recWs.endedUtc == cpUtc && recWs.status == "recovered",
              "Crash recovery closes orphaned session at exact persisted checkpoint timestamp");

        // 8. Deletion protection for entities referenced by historical sessions
        check(!em.remove(empId), "Deletion protection blocks removing employee with sessions");
        check(!pm.remove(projId), "Deletion protection blocks removing project with sessions");
        check(!tm.remove(taskId), "Deletion protection blocks removing task with sessions");
        check(!cm.remove(cliId), "Deletion protection blocks removing client with projects");

        // 9. Overlap detection & manual entry
        WorkSession man;
        man.employeeId = empId;
        man.projectId = projId;
        man.taskId = taskId;
        man.startedUtc = startRec + 100;
        man.endedUtc = startRec + 2000;
        man.seconds = 1900;
        man.paidSeconds = 1900;
        man.billable = true;
        man.rateMinor = 4000;
        bool overlapRejected = false;
        try { sm.createManualSession(man); } catch (...) { overlapRejected = true; }
        check(overlapRejected, "Overlapping manual session rejected");

        // 10. Overnight / midnight calendar-day allocation
        std::tm lt = toLocalTm(utcSeconds());
        lt.tm_hour = 23; lt.tm_min = 0; lt.tm_sec = 0;
        I overnightStart = fromLocalTm(lt) - 86400; // yesterday 23:00 local
        I overnightEnd = overnightStart + 7200;     // today 01:00 local (2 hours)
        WorkSession ov;
        ov.employeeId = empId;
        ov.projectId = projId;
        ov.taskId = taskId;
        ov.startedUtc = overnightStart;
        ov.endedUtc = overnightEnd;
        ov.seconds = 7200;
        ov.paidSeconds = 7200;
        ov.billable = true;
        ov.rateMinor = 4000;
        ov.notes = "Overnight deployment";
        I ovId = sm.createManualSession(ov);
        auto days = sm.allocateByLocalDay(overnightStart - 3600, overnightEnd + 3600, empId);
        check(days.size() == 2 && days[0].totalSeconds == 3600 && days[1].totalSeconds == 3600,
              "Overnight session allocates cleanly across midnight calendar boundary");

        // 11. Session split & merge with audit history
        auto parts = sm.splitSession(ovId, overnightStart + 3600);
        check(parts.first > 0 && parts.second > 0 &&
              sm.getById(parts.first).seconds == 3600 &&
              sm.getById(parts.second).seconds == 3600,
              "Session split divides duration accurately");
        I mergedId = sm.mergeSessions(parts.first, parts.second);
        check(sm.getById(mergedId).seconds == 7200, "Session merge restores combined duration");
        sm.setApprovalStatus(mergedId, "approved", "Local review complete");
        check(sm.getById(mergedId).approvalStatus == "approved", "Timesheet approval workflow status update");

        // 12. Earnings, overtime, salary types, and multi-currency precision (USD, PHP, JPY)
        EarningsEngine ee(db);
        check(earnings(1800, 1000) == 500, "Legacy integer hourly earnings (0.5h @ 10.00 = 5.00)");
        check(EarningsEngine::computeOvertimeMinor(8 * 3600, 2 * 3600, 1000, 1.5) == 11000,
              "Overtime earnings calculation (8h reg + 2h @ 1.5x)");
        check(formatMoney(15000, "JPY") == "JPY 15,000", "Currency formatting handles 0-decimal JPY");
        check(formatMoney(123456, "PHP") == "PHP 1,234.56", "Currency formatting handles 2-decimal PHP");
        ee.setExchangeRate("USD", "PHP", 56.0);
        check(ee.convertMinor(1000, "USD", "PHP") == 56000, "Manual FX rate conversion USD -> PHP");
        auto salBreak = ee.calculate("monthly", 1000000, "PHP", 80 * 3600, 0, 0, 0, 1.5, 50000, 20000);
        check(salBreak.baseEarningsMinor == 500000 && salBreak.netEarningsMinor == 530000,
              "Monthly salary proration with bonuses and deductions");

        // 13. Invoices & payments & HTML rendering
        InvoiceManager im(db);
        S invNum = im.generateNextInvoiceNumber("GEO-");
        I invId = im.createFromSessions(cliId, empId, {mergedId}, invNum,
                                        "2026-12-01", "2026-12-15", "USD", 500, 200, "Thank you");
        Invoice inv = im.getById(invId);
        check(inv.subtotalMinor == 8000 && inv.totalMinor == 8300 && inv.status == "unpaid",
              "Invoice creation calculates subtotal/tax/discount/total");
        im.addPayment(invId, 3000, "Bank");
        check(im.getById(invId).status == "partial", "Invoice partial payment status");
        im.addPayment(invId, 5300, "Bank");
        check(im.getById(invId).status == "paid", "Invoice full payment marks paid");
        check(im.renderPrintableHtml(invId).find(invNum) != S::npos, "Invoice HTML generation");

        // 14. Attendance, holidays, streaks, timezone clocks
        AttendanceManager atm(db);
        atm.clockIn(empId, utcSeconds() - 3600, "Morning shift");
        atm.clockOut(empId, utcSeconds(), "Done");
        check(!atm.list(empId).empty(), "Attendance clock-in and clock-out recorded");
        HolidayRecord hol; hol.holidayDate = "2026-12-25"; hol.name = "Christmas Day";
        atm.addHoliday(hol);
        check(atm.isHoliday("2026-12-25"), "Holiday registration and lookup");
        check(AttendanceManager::formatTimezoneClock(1766592000, "Asia/Manila").find("UTC+08:00") != S::npos,
              "Philippine timezone clock formatting (UTC+08:00)");

        // 15. Monitoring consent & privacy-by-default enforcement
        ActivityMonitor act(db);
        ScreenshotManager scr(db, (tmpDir / "screenshots").string());
        check(!act.isConsented() && !act.isEnabled(), "Activity monitoring disabled by default");
        check(!scr.isConsented() && !scr.isEnabled(), "Screenshot monitoring disabled by default");
        bool actBlocked = false;
        try { act.setEnabled(true); } catch (...) { actBlocked = true; }
        check(actBlocked, "Activity monitoring refuses activation without explicit consent");
        bool scrBlocked = false;
        try { scr.setEnabled(true); } catch (...) { scrBlocked = true; }
        check(scrBlocked, "Screenshot monitoring refuses activation without explicit consent");
        act.addExclusion("keepass.exe");
        check(act.isExcluded("KeePass.exe"), "Activity exclusion matching is case-insensitive");

        // 16. CSV formula injection prevention & JSON escaping & exports
        check(csv("=SUM(A1)") == "\"'=SUM(A1)\"", "CSV formula injection '=' prefix escaped");
        check(csv("+1+1") == "\"'+1+1\"", "CSV formula injection '+' prefix escaped");
        check(csv("@cmd") == "\"'@cmd\"", "CSV formula injection '@' prefix escaped");
        check(csv("\t=1") == "\"'\t=1\"", "CSV formula injection tab prefix escaped");
        check(json("\n") == "\"\\u000a\"", "JSON control char escaping");

        ReportEngine rep(db);
        fs::path csvPath = tmpDir / "export.csv";
        fs::path jsonPath = tmpDir / "export.json";
        fs::path txtPath = tmpDir / "export.txt";
        fs::path htmlPath = tmpDir / "export.html";
        check(rep.exportSessionsCsv(SessionFilter{}, csvPath.string()) && fs::exists(csvPath), "CSV export file generated");
        check(rep.exportSessionsJson(SessionFilter{}, jsonPath.string()) && fs::exists(jsonPath), "JSON export file generated");
        check(rep.exportSessionsTxt(SessionFilter{}, txtPath.string()) && fs::exists(txtPath), "TXT export file generated");
        check(rep.exportSessionsHtml(SessionFilter{}, htmlPath.string()) && fs::exists(htmlPath), "HTML export file generated");

        // 17. CSV import preview & duplicate detection
        fs::path impCsv = tmpDir / "import_test.csv";
        {
            std::ofstream f(impCsv);
            f << "started_utc,ended_utc,employee,project,task,notes,billable\n";
            f << (overnightStart - 10000) << "," << (overnightStart - 6400) << ",Geo,P,T,Imported ok,1\n";
            f << overnightStart << "," << overnightEnd << ",Geo,P,T,Dup overlap,1\n";
        }
        auto prev = sm.previewCsvImport(impCsv.string());
        check(prev.size() == 2 && prev[0].valid && !prev[0].duplicate && prev[1].duplicate,
              "CSV import preview validates rows and flags overlaps/duplicates");
        check(sm.commitCsvImport(prev, empId) == 1, "CSV import commits only non-duplicate valid rows");

        // 18. Notifications deduplication
        NotificationManager nm(db);
        nm.cooldownSeconds = 60;
        check(nm.notify("test", "Alert", "First") && !nm.notify("test", "Alert", "Duplicate"),
              "Notifications deduplicate repeated alerts inside cooldown");

        // 19. Settings persistence & consent-override protection
        SettingsManager stm(db);
        stm.set("theme", "dark");
        check(stm.get("theme") == "dark", "Settings persistence");
        fs::path setJson = tmpDir / "settings.json";
        check(stm.exportJson(setJson.string()), "Settings JSON export");
        stm.set("theme", "light");
        check(stm.importJson(setJson.string()) && stm.get("theme") == "dark", "Settings JSON import");

        // 20. Backup, integrity validation, restore & pre-restore safety backup
        BackupManager bm(db, (tmpDir / "backups").string());
        BackupRecord bk = bm.createBackup("manual");
        S valErr;
        check(bm.validateBackup(bk.filePath, &valErr), "SQLite online backup passes integrity check");
        S safetyPath, resErr;
        check(bm.restoreBackup(bk.filePath, &safetyPath, &resErr) && fs::exists(fs::path(safetyPath)),
              "Database restore creates pre-restore safety backup and verifies integrity");

        // 21. Diagnostics & storage summary
        DiagnosticsManager diag(tmpDir.string());
        diag.info("Test", "Automated verification running");
        StorageSummary ss = diag.computeStorageSummary(dbPath.string(),
            (tmpDir / "screenshots").string(), (tmpDir / "backups").string(), tmpDir.string());
        check(ss.databaseBytes > 0 && ss.backupCount >= 2 && ss.logFileCount >= 1,
              "Diagnostics logging and storage summary calculation");

    } catch (const std::exception& ex) {
        std::cout << "[FATAL EXCEPTION] " << ex.what() << "\n";
        g_failed++;
    }

    std::error_code ec;
    fs::remove_all(tmpDir, ec);

    std::cout << "\n========================================\n"
              << "SUMMARY: " << g_passed << " PASSED, " << g_failed << " FAILED\n"
              << "========================================\n";
    return g_failed == 0 ? 0 : 1;
}
