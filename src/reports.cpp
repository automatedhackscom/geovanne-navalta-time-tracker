#include "core.hpp"
#include "reports.hpp"
#include "finance.hpp"
#include "monitoring.hpp"
#include "attendance.hpp"
#include <cstdio>
#include <fstream>
#include <map>

// Legacy v1 functions preserved & hardened against formula injection
S csv(S s) {
    auto i = s.find_first_not_of(" \t\r\n");
    if (i != S::npos && S("=+-@\t\r").find(s[i]) != S::npos) {
        s = "'" + s;
    } else if (!s.empty() && (s[0] == '\t' || s[0] == '\r')) {
        s = "'" + s;
    }
    S r = "\"";
    for (char c : s) {
        if (c == '\"') r += '\"';
        r += c;
    }
    return r + '\"';
}

S json(S s) {
    S r = "\"";
    for (unsigned char c : s) {
        if (c == '\"' || c == '\\') {
            r += '\\';
            r += static_cast<char>(c);
        } else if (c < 32) {
            char b[8];
            std::snprintf(b, sizeof(b), "\\u%04x", c);
            r += b;
        } else {
            r += static_cast<char>(c);
        }
    }
    return r + '\"';
}

S duration(I s) {
    return geo::formatDuration(s);
}

namespace geo {

bool ReportEngine::exportSessionsCsv(const SessionFilter& filter, const S& filePath) {
    SessionManager sm(db_);
    auto rows = sm.list(filter);
    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;
    f << "\xEF\xBB\xBF"
      << "ID,Started UTC,Ended UTC,Employee,Client,Project,Task,Total Duration,Seconds,"
         "Billable Seconds,Break Seconds,Paid Break,Unpaid Break,Idle Seconds,Billable,"
         "Rate Minor,Currency,Estimated Earnings,Approval Status,Tags,Notes\r\n";
    for (const auto& s : rows) {
        I earn = s.billable ? EarningsEngine::computeHourlyMinor(s.paidSeconds, s.rateMinor) : 0;
        f << csv(std::to_string(s.id)) << ','
          << csv(formatDateTimeUtc(s.startedUtc)) << ','
          << csv(s.endedUtc > 0 ? formatDateTimeUtc(s.endedUtc) : "Active") << ','
          << csv(s.employeeName) << ','
          << csv(s.clientName) << ','
          << csv(s.projectName) << ','
          << csv(s.taskName) << ','
          << csv(formatDuration(s.seconds)) << ','
          << csv(std::to_string(s.seconds)) << ','
          << csv(std::to_string(s.billable ? s.paidSeconds : 0)) << ','
          << csv(std::to_string(s.breakSeconds)) << ','
          << csv(std::to_string(s.paidBreakSeconds)) << ','
          << csv(std::to_string(s.unpaidBreakSeconds)) << ','
          << csv(std::to_string(s.idleSeconds)) << ','
          << csv(s.billable ? "Yes" : "No") << ','
          << csv(std::to_string(s.rateMinor)) << ','
          << csv(s.currency) << ','
          << csv(formatMoney(earn, s.currency)) << ','
          << csv(s.approvalStatus) << ','
          << csv(s.tags) << ','
          << csv(s.notes) << "\r\n";
    }
    f.close();
    return static_cast<bool>(f);
}

bool ReportEngine::exportSessionsJson(const SessionFilter& filter, const S& filePath) {
    SessionManager sm(db_);
    auto rows = sm.list(filter);
    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;
    f << "{\n  \"app\": " << json(GEO_APP_NAME)
      << ",\n  \"version\": " << json(GEO_APP_VERSION)
      << ",\n  \"exported_utc\": " << utcSeconds()
      << ",\n  \"sessions\": [\n";
    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& s = rows[i];
        I earn = s.billable ? EarningsEngine::computeHourlyMinor(s.paidSeconds, s.rateMinor) : 0;
        if (i > 0) f << ",\n";
        f << "    {"
          << "\"id\":" << s.id
          << ",\"started_utc\":" << s.startedUtc
          << ",\"ended_utc\":" << s.endedUtc
          << ",\"employee\":" << json(s.employeeName)
          << ",\"client\":" << json(s.clientName)
          << ",\"project\":" << json(s.projectName)
          << ",\"task\":" << json(s.taskName)
          << ",\"seconds\":" << s.seconds
          << ",\"paid_seconds\":" << s.paidSeconds
          << ",\"break_seconds\":" << s.breakSeconds
          << ",\"idle_seconds\":" << s.idleSeconds
          << ",\"billable\":" << (s.billable ? "true" : "false")
          << ",\"rate_minor\":" << s.rateMinor
          << ",\"currency\":" << json(s.currency)
          << ",\"earnings_minor\":" << earn
          << ",\"approval_status\":" << json(s.approvalStatus)
          << ",\"tags\":" << json(s.tags)
          << ",\"notes\":" << json(s.notes)
          << "}";
    }
    f << "\n  ]\n}\n";
    f.close();
    return static_cast<bool>(f);
}

bool ReportEngine::exportSessionsTxt(const SessionFilter& filter, const S& filePath) {
    SessionManager sm(db_);
    auto rows = sm.list(filter);
    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;
    f << GEO_APP_NAME << " " << GEO_APP_VERSION << " - Timesheet Export\r\n";
    f << "Generated (local): " << formatDateTimeLocal(utcSeconds()) << "\r\n";
    f << "====================================================================\r\n";
    I totalSec = 0, totalBill = 0;
    for (const auto& s : rows) {
        totalSec += s.seconds;
        if (s.billable) totalBill += s.paidSeconds;
        f << "#" << s.id << " | " << formatDateTimeLocal(s.startedUtc)
          << " | " << s.employeeName << " | " << s.projectName
          << " | " << s.taskName << " | " << formatDuration(s.seconds)
          << " | " << (s.billable ? "Billable" : "Non-billable")
          << " | " << s.approvalStatus << " | " << s.notes << "\r\n";
    }
    f << "====================================================================\r\n";
    f << "Total Sessions: " << rows.size()
      << " | Total Time: " << formatDuration(totalSec)
      << " | Billable Time: " << formatDuration(totalBill) << "\r\n";
    f.close();
    return static_cast<bool>(f);
}

bool ReportEngine::exportSessionsHtml(const SessionFilter& filter, const S& filePath, const S& title) {
    SessionManager sm(db_);
    auto rows = sm.list(filter);
    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;
    f << "<!DOCTYPE html><html><head><meta charset='utf-8'><title>" << escapeHtml(title)
      << "</title><style>"
      << "body{font-family:Segoe UI,Arial,sans-serif;margin:24px;color:#111827;}"
      << "h1{margin:0 0 4px 0;font-size:22px;}"
      << ".meta{color:#6B7280;font-size:12px;margin-bottom:16px;}"
      << "table{width:100%;border-collapse:collapse;font-size:12px;}"
      << "th,td{border:1px solid #D1D5DB;padding:6px 8px;text-align:left;}"
      << "th{background:#F3F4F6;font-weight:600;}"
      << ".right{text-align:right;}"
      << ".tot{font-weight:700;background:#EFF6FF;}"
      << "@media print{body{margin:8mm;}}"
      << "</style></head><body>"
      << "<h1>" << escapeHtml(title) << "</h1>"
      << "<div class='meta'>" << GEO_APP_NAME << " " << GEO_APP_VERSION
      << " &middot; Generated " << escapeHtml(formatDateTimeLocal(utcSeconds()))
      << "</div><table><thead><tr>"
      << "<th>ID</th><th>Started (Local)</th><th>Employee</th><th>Client</th>"
      << "<th>Project</th><th>Task</th><th>Duration</th><th>Billable</th>"
      << "<th>Earnings</th><th>Status</th><th>Notes</th></tr></thead><tbody>";

    I totalSec = 0, totalBill = 0;
    for (const auto& s : rows) {
        totalSec += s.seconds;
        if (s.billable) totalBill += s.paidSeconds;
        I earn = s.billable ? EarningsEngine::computeHourlyMinor(s.paidSeconds, s.rateMinor) : 0;
        f << "<tr><td>" << s.id << "</td>"
          << "<td>" << escapeHtml(formatDateTimeLocal(s.startedUtc)) << "</td>"
          << "<td>" << escapeHtml(s.employeeName) << "</td>"
          << "<td>" << escapeHtml(s.clientName) << "</td>"
          << "<td>" << escapeHtml(s.projectName) << "</td>"
          << "<td>" << escapeHtml(s.taskName) << "</td>"
          << "<td class='right'>" << formatDuration(s.seconds) << "</td>"
          << "<td>" << (s.billable ? "Yes" : "No") << "</td>"
          << "<td class='right'>" << escapeHtml(formatMoney(earn, s.currency)) << "</td>"
          << "<td>" << escapeHtml(s.approvalStatus) << "</td>"
          << "<td>" << escapeHtml(s.notes) << "</td></tr>";
    }
    f << "<tr class='tot'><td colspan='6'>Totals (" << rows.size() << " sessions)</td>"
      << "<td class='right'>" << formatDuration(totalSec) << "</td>"
      << "<td colspan='4'>Billable: " << formatDuration(totalBill) << "</td></tr>"
      << "</tbody></table></body></html>";
    f.close();
    return static_cast<bool>(f);
}

S ReportEngine::generateSummaryText(I startUtc, I endUtc, I employeeId) {
    SessionManager sm(db_);
    auto days = sm.allocateByLocalDay(startUtc, endUtc, employeeId);
    CalendarDayAllocation tot = sm.totalsForRange(startUtc, endUtc, employeeId);
    std::ostringstream os;
    os << "WORK SUMMARY (" << formatDateLocal(startUtc) << " to " << formatDateLocal(endUtc) << ")\r\n"
       << "Total Worked:   " << formatDuration(tot.totalSeconds) << "\r\n"
       << "Billable Time:  " << formatDuration(tot.billableSeconds) << "\r\n"
       << "Non-Billable:   " << formatDuration(std::max<I>(0, tot.totalSeconds - tot.billableSeconds)) << "\r\n"
       << "Total Breaks:   " << formatDuration(tot.breakSeconds)
       << " (Paid: " << formatDuration(tot.paidBreakSeconds)
       << ", Unpaid: " << formatDuration(tot.unpaidBreakSeconds) << ")\r\n"
       << "Idle Detected:  " << formatDuration(tot.idleSeconds) << "\r\n\r\n"
       << "Daily Breakdown:\r\n";
    for (const auto& d : days) {
        os << "  " << d.date << "  | Total: " << formatDuration(d.totalSeconds)
           << " | Billable: " << formatDuration(d.billableSeconds)
           << " | Break: " << formatDuration(d.breakSeconds) << "\r\n";
    }
    if (days.empty()) os << "  (No sessions recorded in this date range.)\r\n";
    return os.str();
}

S ReportEngine::generateClientEarningsText(I startUtc, I endUtc) {
    auto rows = db_.query(
        "SELECT COALESCE(c.name,'(Unassigned Client)'), s.currency, "
        "COALESCE(SUM(CASE WHEN s.billable=1 THEN s.paid ELSE 0 END),0), "
        "COALESCE(SUM(CASE WHEN s.billable=1 THEN (s.paid*s.rate+1800)/3600 ELSE 0 END),0) "
        "FROM sessions s "
        "LEFT JOIN projects p ON p.id=s.project_id "
        "LEFT JOIN clients c ON c.id=p.client_id "
        "WHERE s.started>=? AND s.started<=? "
        "GROUP BY c.name, s.currency ORDER BY c.name",
        {std::to_string(startUtc), std::to_string(endUtc)});
    std::ostringstream os;
    os << "CLIENT EARNINGS REPORT\r\n";
    for (const auto& r : rows) {
        I billSec = parseLongSafe(r[2]);
        I earn = parseLongSafe(r[3]);
        os << "  " << r[0] << " | Billable: " << formatDuration(billSec)
           << " | Earnings: " << formatMoney(earn, r[1].empty() ? "USD" : r[1]) << "\r\n";
    }
    if (rows.empty()) os << "  (No sessions recorded in this date range.)\r\n";
    return os.str();
}

S ReportEngine::generateProjectProfitabilityText(I startUtc, I endUtc) {
    ProjectManager pm(db_);
    auto projects = pm.list("", true);
    std::ostringstream os;
    os << "PROJECT PROFITABILITY & PROGRESS REPORT\r\n";
    for (const auto& p : projects) {
        double pct = p.estimatedSeconds > 0
            ? (100.0 * static_cast<double>(p.trackedSeconds) / static_cast<double>(p.estimatedSeconds))
            : 0.0;
        char pctBuf[32];
        std::snprintf(pctBuf, sizeof(pctBuf), "%.1f%%", pct);
        I estEarn = p.billingType == "fixed"
            ? p.fixedPriceMinor
            : EarningsEngine::computeHourlyMinor(p.billableSeconds, p.hourlyRateMinor);
        os << "  " << p.name << " (" << (p.clientName.empty() ? "No client" : p.clientName) << ")"
           << " | Tracked: " << formatDurationHm(p.trackedSeconds)
           << " / Est: " << formatDurationHm(p.estimatedSeconds) << " (" << pctBuf << ")"
           << " | Tasks: " << p.completedTasks << "/" << p.totalTasks
           << " | Value: " << formatMoney(estEarn, p.currency) << "\r\n";
    }
    (void)startUtc; (void)endUtc;
    if (projects.empty()) os << "  (No projects found.)\r\n";
    return os.str();
}

S ReportEngine::generateTaskCompletionText(I projectId) {
    TaskManager tm(db_);
    auto tasks = tm.list(projectId, "", false);
    int done = 0;
    std::ostringstream os;
    os << "TASK COMPLETION REPORT\r\n";
    for (const auto& t : tasks) {
        if (t.completed) done++;
        os << "  [" << (t.completed ? "X" : " ") << "] " << t.name
           << " | Project: " << t.projectName
           << " | Priority: " << t.priority
           << " | Actual: " << formatDurationHm(t.actualSeconds)
           << " / Est: " << formatDurationHm(t.estimatedSeconds) << "\r\n";
    }
    os << "Completed: " << done << " / " << tasks.size() << "\r\n";
    return os.str();
}

S ReportEngine::generateOvertimeText(I startUtc, I endUtc, I dailyLimitSec) {
    SessionManager sm(db_);
    auto days = sm.allocateByLocalDay(startUtc, endUtc, 0);
    I totOt = 0;
    std::ostringstream os;
    os << "OVERTIME REPORT (Daily threshold: " << formatDurationHm(dailyLimitSec) << ")\r\n";
    for (const auto& d : days) {
        I ot = d.totalSeconds > dailyLimitSec ? (d.totalSeconds - dailyLimitSec) : 0;
        if (ot > 0) {
            totOt += ot;
            os << "  " << d.date << " | Worked: " << formatDuration(d.totalSeconds)
               << " | Overtime: " << formatDuration(ot) << "\r\n";
        }
    }
    os << "Total Overtime: " << formatDuration(totOt) << "\r\n";
    return os.str();
}

S ReportEngine::generateAttendanceText(const S& startDate, const S& endDate, I employeeId) {
    AttendanceManager am(db_);
    auto recs = am.list(employeeId, startDate, endDate);
    std::ostringstream os;
    os << "ATTENDANCE REPORT (" << startDate << " to " << endDate << ")\r\n";
    for (const auto& a : recs) {
        os << "  " << a.workDate << " | " << a.employeeName
           << " | In: " << formatDateTimeLocal(a.clockInUtc)
           << " | Out: " << (a.clockOutUtc > 0 ? formatDateTimeLocal(a.clockOutUtc) : "Active")
           << " | Worked: " << formatDuration(a.workedSeconds)
           << " | Late: " << a.lateMinutes << "m"
           << " | Early: " << a.earlyOutMinutes << "m"
           << " | " << a.status << "\r\n";
    }
    if (recs.empty()) os << "  (No attendance records found.)\r\n";
    return os.str();
}

S ReportEngine::generateActivityText(I startUtc, I endUtc, I employeeId) {
    ActivityMonitor am(db_);
    auto byApp = am.summarizeByApp(startUtc, endUtc, employeeId);
    auto byCat = am.summarizeByCategory(startUtc, endUtc, employeeId);
    std::ostringstream os;
    os << "APPLICATION ACTIVITY REPORT\r\n"
       << "(Note: Application usage duration is separate from work quality or actual productivity.)\r\n\r\n"
       << "By Category:\r\n";
    for (const auto& kv : byCat) {
        os << "  " << kv.first << ": " << formatDuration(kv.second) << "\r\n";
    }
    os << "\r\nBy Application:\r\n";
    for (const auto& kv : byApp) {
        os << "  " << kv.first << ": " << formatDuration(kv.second) << "\r\n";
    }
    if (byApp.empty()) os << "  (No activity recorded. Activity monitoring is disabled until explicitly consented.)\r\n";
    return os.str();
}

S ReportEngine::generateIdleText(I startUtc, I endUtc, I employeeId) {
    IdleDetector id(db_);
    auto events = id.list(startUtc, endUtc, employeeId);
    I tot = 0;
    std::ostringstream os;
    os << "IDLE-TIME REPORT\r\n"
       << "(Note: Idle time alone does not measure employee work quality.)\r\n\r\n";
    for (const auto& e : events) {
        tot += e.durationSeconds;
        os << "  " << formatDateTimeLocal(e.startedUtc) << " | Duration: "
           << formatDuration(e.durationSeconds) << " | Action: " << e.action << "\r\n";
    }
    os << "Total Recorded Idle: " << formatDuration(tot) << "\r\n";
    return os.str();
}

S ReportEngine::generateEndOfDaySummary(I employeeId, I dayUtc) {
    I ref = dayUtc > 0 ? dayUtc : utcSeconds();
    std::tm lt = toLocalTm(ref);
    lt.tm_hour = 0; lt.tm_min = 0; lt.tm_sec = 0;
    I start = fromLocalTm(lt);
    I end = start + 86399;
    std::ostringstream os;
    os << "=== END OF DAY SUMMARY (" << formatDateLocal(ref) << ") ===\r\n\r\n"
       << generateSummaryText(start, end, employeeId) << "\r\n"
       << generateClientEarningsText(start, end) << "\r\n"
       << generateIdleText(start, end, employeeId);
    return os.str();
}

S ReportEngine::generatePrintableHtmlReport(const S& title, const S& bodyPreText) {
    std::ostringstream os;
    os << "<!DOCTYPE html><html><head><meta charset='utf-8'><title>" << escapeHtml(title)
       << "</title><style>body{font-family:Segoe UI,Arial,sans-serif;margin:24px;color:#111827;}"
       << "pre{background:#F9FAFB;border:1px solid #E5E7EB;padding:16px;font-family:Consolas,monospace;font-size:12px;white-space:pre-wrap;}"
       << "</style></head><body><h1>" << escapeHtml(title) << "</h1>"
       << "<p style='color:#6B7280;font-size:12px;'>" << GEO_APP_NAME << " " << GEO_APP_VERSION
       << " &middot; Generated " << escapeHtml(formatDateTimeLocal(utcSeconds())) << "</p>"
       << "<pre>" << escapeHtml(bodyPreText) << "</pre></body></html>";
    return os.str();
}

I ReportEngine::saveTemplate(const ReportTemplate& t) {
    if (trim(t.name).empty()) throw std::runtime_error("Report template name required");
    if (t.id > 0) {
        db_.run("UPDATE report_templates SET name=?,report_type=?,date_range=?,columns=?,"
                "format=?,employee_id=?,client_id=?,project_id=? WHERE id=?",
                {trim(t.name), t.reportType, t.dateRange, t.columns, t.format,
                 std::to_string(t.employeeId), std::to_string(t.clientId),
                 std::to_string(t.projectId), std::to_string(t.id)});
        return t.id;
    }
    db_.run("INSERT INTO report_templates(name,report_type,date_range,columns,format,"
            "employee_id,client_id,project_id) VALUES(?,?,?,?,?,?,?,?)",
            {trim(t.name), t.reportType, t.dateRange, t.columns, t.format,
             std::to_string(t.employeeId), std::to_string(t.clientId), std::to_string(t.projectId)});
    return db_.lastInsertId();
}

void ReportEngine::deleteTemplate(I id) {
    db_.run("DELETE FROM report_templates WHERE id=?", {std::to_string(id)});
}

std::vector<ReportTemplate> ReportEngine::listTemplates() {
    auto rows = db_.query("SELECT id,name,report_type,date_range,columns,format,employee_id,client_id,project_id "
                          "FROM report_templates ORDER BY name");
    std::vector<ReportTemplate> out;
    for (const auto& r : rows) {
        ReportTemplate t;
        t.id = parseLongSafe(r[0]);
        t.name = r[1];
        t.reportType = r[2];
        t.dateRange = r[3];
        t.columns = r[4];
        t.format = r[5];
        t.employeeId = parseLongSafe(r[6]);
        t.clientId = parseLongSafe(r[7]);
        t.projectId = parseLongSafe(r[8]);
        out.push_back(t);
    }
    return out;
}

} // namespace geo
