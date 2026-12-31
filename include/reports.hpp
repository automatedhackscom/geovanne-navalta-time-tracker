#pragma once

#include "core.hpp"
#include "models.hpp"
#include "managers.hpp"

namespace geo {

class ReportEngine {
public:
    explicit ReportEngine(DB& db) : db_(db) {}

    // Export sessions to CSV (Excel/Sheets safe, formula injection guarded), JSON, TXT, or printable HTML
    bool exportSessionsCsv(const SessionFilter& filter, const S& filePath);
    bool exportSessionsJson(const SessionFilter& filter, const S& filePath);
    bool exportSessionsTxt(const SessionFilter& filter, const S& filePath);
    bool exportSessionsHtml(const SessionFilter& filter, const S& filePath, const S& title = "Timesheet Report");

    // Analytical reports
    S generateSummaryText(I startUtc, I endUtc, I employeeId = 0);
    S generateClientEarningsText(I startUtc, I endUtc);
    S generateProjectProfitabilityText(I startUtc, I endUtc);
    S generateTaskCompletionText(I projectId = 0);
    S generateOvertimeText(I startUtc, I endUtc, I dailyLimitSec = 8 * 3600);
    S generateAttendanceText(const S& startDate, const S& endDate, I employeeId = 0);
    S generateActivityText(I startUtc, I endUtc, I employeeId = 0);
    S generateIdleText(I startUtc, I endUtc, I employeeId = 0);
    S generateEndOfDaySummary(I employeeId = 0, I dayUtc = 0);
    S generatePrintableHtmlReport(const S& title, const S& bodyPreText);

    // Custom Report Templates
    I saveTemplate(const ReportTemplate& t);
    void deleteTemplate(I id);
    std::vector<ReportTemplate> listTemplates();

private:
    DB& db_;
};

} // namespace geo
