#include "ui.hpp"

#ifdef _WIN32
#include <filesystem>

namespace fs = std::filesystem;

namespace geo {

S toUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    S s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring toWide(const S& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

AppController::AppController(const S& dataRoot, bool portableMode)
    : dataRoot_(dataRoot), portable_(portableMode) {
    fs::path root(dataRoot_);
    fs::create_directories(root);
    fs::create_directories(root / "backups");
    fs::create_directories(root / "screenshots");
    fs::create_directories(root / "exports");
    fs::create_directories(root / "logs");

    diagnostics_ = std::make_unique<DiagnosticsManager>(dataRoot_);
    diagnostics_->info("App", S("Starting ") + GEO_APP_NAME + " v" + GEO_APP_VERSION +
                              (portable_ ? " [Portable Mode]" : " [LocalAppData Mode]"));

    db_ = std::make_unique<DB>((root / "tracker.db").string());
    settings_ = std::make_unique<SettingsManager>(*db_);
    notifications_ = std::make_unique<NotificationManager>(*db_);
    backups_ = std::make_unique<BackupManager>(*db_, (root / "backups").string());
    employees_ = std::make_unique<EmployeeManager>(*db_);
    clients_ = std::make_unique<ClientManager>(*db_);
    projects_ = std::make_unique<ProjectManager>(*db_);
    tasks_ = std::make_unique<TaskManager>(*db_);
    sessions_ = std::make_unique<SessionManager>(*db_);
    idle_ = std::make_unique<IdleDetector>(*db_);
    activity_ = std::make_unique<ActivityMonitor>(*db_);
    screenshots_ = std::make_unique<ScreenshotManager>(*db_, (root / "screenshots").string());
    earnings_ = std::make_unique<EarningsEngine>(*db_);
    invoices_ = std::make_unique<InvoiceManager>(*db_);
    attendance_ = std::make_unique<AttendanceManager>(*db_);
    reports_ = std::make_unique<ReportEngine>(*db_);

    // Apply persisted configuration
    timer_.paidBreaksCountAsBillable = settings_->getBool("paid_breaks_billable", true);
    idle_->enabled = settings_->getBool("idle_enabled", true);
    idle_->thresholdSeconds = settings_->getInt("idle_threshold_sec", 300);
    idle_->autoPause = settings_->getBool("idle_auto_pause", false);
    screenshots_->intervalSeconds = static_cast<int>(settings_->getInt("screenshot_interval_sec", 600));
    screenshots_->jpegQuality = static_cast<int>(settings_->getInt("screenshot_quality", 75));
    screenshots_->blurEnabled = settings_->getBool("screenshot_blur", false);
    screenshots_->retentionDays = static_cast<int>(settings_->getInt("screenshot_retention_days", 30));
    screenshots_->storageLimitMB = settings_->getInt("screenshot_storage_mb", 500);

    ensureDefaultProfile();
}

AppController::~AppController() {
    if (activeSessionId_ > 0) {
        try {
            checkpointActiveSession();
        } catch (...) {}
    }
    diagnostics_->info("App", "Shutting down cleanly.");
}

void AppController::ensureDefaultProfile() {
    auto emps = employees_->list("", true);
    if (emps.empty()) {
        Employee def;
        def.fullName = "Default Employee";
        def.employeeCode = "EMP-001";
        def.jobTitle = "Specialist";
        def.employmentType = "Hourly";
        def.salaryType = "hourly";
        def.rateMinor = 1000;
        def.currency = settings_->get("default_currency", "USD");
        def.employeeTimezone = settings_->get("primary_timezone", "Asia/Manila");
        def.employerTimezone = settings_->get("secondary_timezone", "UTC");
        activeEmployeeId_ = employees_->create(def);
    } else {
        activeEmployeeId_ = emps[0].id;
    }
}

void AppController::recoverOrphansIfAny(HWND hwnd) {
    std::vector<S> summaries;
    int n = sessions_->recoverOrphanedSessions(&summaries);
    if (n > 0) {
        S msg = "Recovered " + std::to_string(n) +
                " unfinished session(s) from an unexpected shutdown using last persisted checkpoint:\r\n\r\n";
        for (const auto& s : summaries) msg += "- " + s + "\r\n";
        diagnostics_->warn("Recovery", msg);
        MessageBoxW(hwnd, toWide(msg).c_str(), L"Session Crash Recovery", MB_OK | MB_ICONINFORMATION);
    }
}

I AppController::startTracking(I employeeId, I projectId, I taskId, bool billable,
                               const S& notes, const S& tags) {
    if (activeSessionId_ > 0) {
        throw std::runtime_error("A session is already active.");
    }
    I rate = 0;
    S cur = "USD";
    if (employeeId > 0) {
        Employee e = employees_->getById(employeeId);
        rate = e.rateMinor;
        cur = e.currency;
    }
    if (projectId > 0) {
        Project p = projects_->getById(projectId);
        if (p.hourlyRateMinor > 0) {
            rate = p.hourlyRateMinor;
            cur = p.currency;
        }
    }
    timer_.reset();
    timer_.paidBreaksCountAsBillable = settings_->getBool("paid_breaks_billable", true);
    I sid = sessions_->startSession(employeeId, projectId, taskId, billable, rate, cur, notes, tags);
    activeSessionId_ = sid;
    activeEmployeeId_ = employeeId;
    timer_.change(Timer::Working);
    diagnostics_->info("Timer", "Started session #" + std::to_string(sid));
    return sid;
}

void AppController::pauseTracking() {
    if (activeSessionId_ <= 0) return;
    timer_.change(Timer::Paused);
    checkpointActiveSession();
    diagnostics_->info("Timer", "Paused session #" + std::to_string(activeSessionId_));
}

void AppController::resumeTracking() {
    if (activeSessionId_ <= 0) return;
    timer_.change(Timer::Working);
    checkpointActiveSession();
    diagnostics_->info("Timer", "Resumed session #" + std::to_string(activeSessionId_));
}

void AppController::startBreak(bool paid) {
    if (activeSessionId_ <= 0) return;
    timer_.change(paid ? Timer::PaidBreak : Timer::UnpaidBreak);
    checkpointActiveSession();
    diagnostics_->info("Timer", S(paid ? "Paid" : "Unpaid") + " break on session #" + std::to_string(activeSessionId_));
}

void AppController::stopTracking() {
    if (activeSessionId_ <= 0) return;
    timer_.change(Timer::Stopped);
    sessions_->stopSession(activeSessionId_, timer_);
    diagnostics_->info("Timer", "Stopped session #" + std::to_string(activeSessionId_) +
                                " elapsed=" + formatDuration(timer_.elapsed()));
    activeSessionId_ = 0;
    timer_.reset();
}

void AppController::checkpointActiveSession() {
    if (activeSessionId_ <= 0) return;
    sessions_->checkpoint(activeSessionId_, timer_);
}

} // namespace geo

#endif // _WIN32
