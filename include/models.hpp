#pragma once

#include "core.hpp"

namespace geo {

struct Employee {
    I id = 0;
    S employeeCode;
    S fullName;
    S email;
    S jobTitle;
    S company;
    S employmentType = "Hourly"; // Hourly, Daily, Weekly, Monthly, Contractor
    S profileImagePath;
    I rateMinor = 0;             // minor currency units (e.g. cents)
    S salaryType = "hourly";     // hourly, daily, weekly, monthly
    S currency = "USD";
    double overtimeMultiplier = 1.5;
    S employeeTimezone = "Asia/Manila";
    S employerTimezone = "UTC";
    I dailyTargetSeconds = 8 * 3600;
    I weeklyTargetSeconds = 40 * 3600;
    S scheduleSummary = "Mon-Fri 09:00-17:00";
    S notes;
    bool archived = false;
    I createdAt = 0;
    I updatedAt = 0;
};

struct Client {
    I id = 0;
    S companyName;
    S contactPerson;
    S email;
    S phone;
    S address;
    S currency = "USD";
    I defaultRateMinor = 0;
    S notes;
    bool archived = false;
    I createdAt = 0;
    I updatedAt = 0;
};

struct Project {
    I id = 0;
    I clientId = 0;
    S clientName;
    S name;
    S description;
    S billingType = "hourly"; // hourly, fixed
    I hourlyRateMinor = 0;
    I fixedPriceMinor = 0;
    S currency = "USD";
    I estimatedSeconds = 0;
    S deadline;               // YYYY-MM-DD
    S status = "active";      // active, on_hold, completed, archived
    S colorHex = "#2563EB";
    bool billable = true;
    bool favorite = false;
    I budgetAlertPercent = 80;
    S notes;
    bool archived = false;
    I createdAt = 0;
    I updatedAt = 0;
    // Computed aggregates
    I trackedSeconds = 0;
    I billableSeconds = 0;
    I totalTasks = 0;
    I completedTasks = 0;
};

struct Task {
    I id = 0;
    I projectId = 0;
    S projectName;
    S name;
    S description;
    S priority = "medium"; // low, medium, high, urgent
    S deadline;            // YYYY-MM-DD
    I estimatedSeconds = 0;
    I actualSeconds = 0;
    bool completed = false;
    bool favorite = false;
    S tags;
    bool archived = false;
    I createdAt = 0;
    I updatedAt = 0;
};

struct WorkSession {
    I id = 0;
    I employeeId = 0;
    S employeeName;
    I clientId = 0;
    S clientName;
    I projectId = 0;
    S projectName;
    I taskId = 0;
    S taskName;
    I startedUtc = 0;
    I endedUtc = 0;
    I checkpointUtc = 0;
    I seconds = 0;
    I paidSeconds = 0;
    I breakSeconds = 0;
    I paidBreakSeconds = 0;
    I unpaidBreakSeconds = 0;
    I pausedSeconds = 0;
    I idleSeconds = 0;
    I elapsedMs = 0;
    I paidMs = 0;
    I breakMs = 0;
    bool billable = true;
    I rateMinor = 0;
    S currency = "USD";
    S notes;
    S description;
    S tags;
    S status = "stopped";        // working, paused, paid_break, unpaid_break, stopped, recovered
    S approvalStatus = "draft";  // draft, submitted, approved, rejected
    bool isManual = false;
    I createdAt = 0;
    I updatedAt = 0;
};

struct SessionTemplate {
    I id = 0;
    S name;
    I employeeId = 0;
    I projectId = 0;
    I taskId = 0;
    bool billable = true;
    S notes;
    S tags;
};

struct IdleEvent {
    I id = 0;
    I sessionId = 0;
    I employeeId = 0;
    I startedUtc = 0;
    I endedUtc = 0;
    I durationSeconds = 0;
    S action = "kept"; // kept, discarded, auto_paused
    I createdAt = 0;
};

struct AppActivityRecord {
    I id = 0;
    I sessionId = 0;
    I employeeId = 0;
    S executableName;
    S category = "neutral"; // productive, neutral, unproductive
    I startedUtc = 0;
    I durationSeconds = 0;
};

struct ScreenshotRecord {
    I id = 0;
    I sessionId = 0;
    I employeeId = 0;
    I projectId = 0;
    S filePath;
    I capturedUtc = 0;
    I fileSizeBytes = 0;
    bool blurred = false;
    int monitorIndex = 0;
};

struct CompensationRecord {
    I id = 0;
    I employeeId = 0;
    S salaryType = "hourly";
    I rateMinor = 0;
    S currency = "USD";
    double overtimeMultiplier = 1.5;
    I effectiveFromUtc = 0;
    S notes;
};

struct WorkSchedule {
    I id = 0;
    I employeeId = 0;
    S name = "Standard";
    S workDays = "1,2,3,4,5"; // 0=Sun..6=Sat
    S shiftStart = "09:00";   // HH:MM
    S shiftEnd = "17:00";     // HH:MM (can be <= shiftStart for overnight)
    bool overnight = false;
    bool flexible = false;
    I scheduledBreakMinutes = 60;
    I dailyTargetSeconds = 8 * 3600;
    I weeklyTargetSeconds = 40 * 3600;
    S timezone = "Asia/Manila";
};

struct AttendanceRecord {
    I id = 0;
    I employeeId = 0;
    S employeeName;
    S workDate; // YYYY-MM-DD
    I clockInUtc = 0;
    I clockOutUtc = 0;
    I workedSeconds = 0;
    I lateMinutes = 0;
    I earlyOutMinutes = 0;
    S status = "present"; // present, late, early_out, absent, holiday, day_off
    S notes;
};

struct HolidayRecord {
    I id = 0;
    S holidayDate; // YYYY-MM-DD
    S name;
    bool isDayOff = true;
};

struct PayrollPeriod {
    I id = 0;
    S name;
    S periodType = "biweekly"; // weekly, biweekly, semimonthly, monthly, custom
    S startDate;
    S endDate;
    S status = "open"; // open, closed, paid
};

struct InvoiceItem {
    I id = 0;
    I invoiceId = 0;
    I sessionId = 0;
    S description;
    double quantityHours = 0.0;
    I unitRateMinor = 0;
    I amountMinor = 0;
};

struct InvoicePayment {
    I id = 0;
    I invoiceId = 0;
    I paidUtc = 0;
    I amountMinor = 0;
    S method;
    S reference;
    S notes;
};

struct Invoice {
    I id = 0;
    S invoiceNumber;
    I clientId = 0;
    S clientName;
    I employeeId = 0;
    S employeeName;
    S issueDate;
    S dueDate;
    S currency = "USD";
    I subtotalMinor = 0;
    I taxMinor = 0;
    I discountMinor = 0;
    I totalMinor = 0;
    I paidMinor = 0;
    S status = "unpaid"; // draft, unpaid, partial, paid, overdue
    S notes;
    std::vector<InvoiceItem> items;
    std::vector<InvoicePayment> payments;
};

struct ReportTemplate {
    I id = 0;
    S name;
    S reportType = "summary"; // summary, client_earnings, project_profitability, activity, idle, overtime, attendance
    S dateRange = "weekly";   // daily, weekly, monthly, custom
    S columns = "date,employee,project,task,duration,billable,earnings";
    S format = "csv";         // csv, json, txt, html
    I employeeId = 0;
    I clientId = 0;
    I projectId = 0;
};

struct BackupRecord {
    I id = 0;
    S filePath;
    I createdUtc = 0;
    I sizeBytes = 0;
    S backupType = "manual"; // manual, auto, pre_restore
    S integrityStatus = "ok";
};

struct DatabaseHealth {
    S path;
    I fileSizeBytes = 0;
    int schemaVersion = 0;
    S integrityStatus;
    I totalSessions = 0;
    I totalEmployees = 0;
    I totalClients = 0;
    I totalProjects = 0;
    I totalTasks = 0;
    I totalBackups = 0;
    I lastBackupUtc = 0;
};

struct StorageSummary {
    I databaseBytes = 0;
    I screenshotsBytes = 0;
    I backupsBytes = 0;
    I exportsBytes = 0;
    I logsBytes = 0;
    I screenshotCount = 0;
    I backupCount = 0;
    I logFileCount = 0;
};

struct CalendarDayAllocation {
    S date; // YYYY-MM-DD (local)
    I totalSeconds = 0;
    I billableSeconds = 0;
    I breakSeconds = 0;
    I paidBreakSeconds = 0;
    I unpaidBreakSeconds = 0;
    I idleSeconds = 0;
};

struct EarningsBreakdown {
    I totalSeconds = 0;
    I regularSeconds = 0;
    I overtimeSeconds = 0;
    I billableSeconds = 0;
    I paidBreakSeconds = 0;
    I unpaidBreakSeconds = 0;
    I baseEarningsMinor = 0;
    I overtimeEarningsMinor = 0;
    I bonusesMinor = 0;
    I deductionsMinor = 0;
    I grossEarningsMinor = 0;
    I netEarningsMinor = 0;
    S currency = "USD";
};

} // namespace geo
