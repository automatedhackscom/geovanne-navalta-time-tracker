#pragma once

#include "core.hpp"
#include "models.hpp"
#include "database.hpp"
#include "timer.hpp"
#include "managers.hpp"
#include "monitoring.hpp"
#include "finance.hpp"
#include "attendance.hpp"
#include "reports.hpp"
#include "system_services.hpp"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>

namespace geo {

class SystemTray {
public:
    SystemTray() = default;
    ~SystemTray();
    bool install(HWND hwnd, HICON icon, const wchar_t* tooltip);
    void remove();
    void updateTooltip(const wchar_t* tooltip);
    void showBalloon(const wchar_t* title, const wchar_t* message);
    void showContextMenu(HWND hwnd, bool sessionActive, bool paused);
private:
    NOTIFYICONDATAW nid_{};
    bool installed_ = false;
};

class FloatingTimer {
public:
    FloatingTimer() = default;
    ~FloatingTimer();
    bool create(HINSTANCE inst, HWND parentOwner);
    void show(bool visible);
    bool isVisible() const;
    void setOpacity(unsigned char alpha); // 60..255
    void updateDisplay(const S& projectText, const S& elapsedText, const S& stateText, bool paused);
    void savePosition(SettingsManager& settings);
    void restorePosition(SettingsManager& settings);
    HWND handle() const { return hwnd_; }
private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    HWND btnPause_ = nullptr;
    HWND btnStop_ = nullptr;
    HWND btnOpen_ = nullptr;
    S projectText_;
    S elapsedText_ = "00:00:00";
    S stateText_ = "Stopped";
    bool paused_ = false;
    bool darkTheme_ = false;
};

class AppController {
public:
    explicit AppController(const S& dataRoot, bool portableMode);
    ~AppController();

    S dataRoot() const { return dataRoot_; }
    bool isPortable() const { return portable_; }

    DB& db() { return *db_; }
    Timer& timer() { return timer_; }
    PomodoroTimer& pomodoro() { return pomodoro_; }
    EmployeeManager& employees() { return *employees_; }
    ClientManager& clients() { return *clients_; }
    ProjectManager& projects() { return *projects_; }
    TaskManager& tasks() { return *tasks_; }
    SessionManager& sessions() { return *sessions_; }
    IdleDetector& idle() { return *idle_; }
    ActivityMonitor& activity() { return *activity_; }
    ScreenshotManager& screenshots() { return *screenshots_; }
    EarningsEngine& earnings() { return *earnings_; }
    InvoiceManager& invoices() { return *invoices_; }
    AttendanceManager& attendance() { return *attendance_; }
    ReportEngine& reports() { return *reports_; }
    SettingsManager& settings() { return *settings_; }
    NotificationManager& notifications() { return *notifications_; }
    BackupManager& backups() { return *backups_; }
    DiagnosticsManager& diagnostics() { return *diagnostics_; }

    I activeSessionId() const { return activeSessionId_; }
    I activeEmployeeId() const { return activeEmployeeId_; }
    void setActiveEmployeeId(I id) { activeEmployeeId_ = id; }

    I startTracking(I employeeId, I projectId, I taskId, bool billable,
                    const S& notes, const S& tags);
    void pauseTracking();
    void resumeTracking();
    void startBreak(bool paid);
    void stopTracking();
    void checkpointActiveSession();
    void recoverOrphansIfAny(HWND hwnd);
    void ensureDefaultProfile();

private:
    S dataRoot_;
    bool portable_ = false;
    std::unique_ptr<DiagnosticsManager> diagnostics_;
    std::unique_ptr<DB> db_;
    std::unique_ptr<SettingsManager> settings_;
    std::unique_ptr<NotificationManager> notifications_;
    std::unique_ptr<BackupManager> backups_;
    std::unique_ptr<EmployeeManager> employees_;
    std::unique_ptr<ClientManager> clients_;
    std::unique_ptr<ProjectManager> projects_;
    std::unique_ptr<TaskManager> tasks_;
    std::unique_ptr<SessionManager> sessions_;
    std::unique_ptr<IdleDetector> idle_;
    std::unique_ptr<ActivityMonitor> activity_;
    std::unique_ptr<ScreenshotManager> screenshots_;
    std::unique_ptr<EarningsEngine> earnings_;
    std::unique_ptr<InvoiceManager> invoices_;
    std::unique_ptr<AttendanceManager> attendance_;
    std::unique_ptr<ReportEngine> reports_;

    Timer timer_;
    PomodoroTimer pomodoro_;
    I activeSessionId_ = 0;
    I activeEmployeeId_ = 0;
};

int runMainWindow(HINSTANCE inst, int showCmd, AppController& app);

// UTF-8 / UTF-16 helpers for Win32
S toUtf8(const std::wstring& w);
std::wstring toWide(const S& s);

} // namespace geo

#endif // _WIN32
