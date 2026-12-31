#pragma once

#include "core.hpp"
#include "models.hpp"

namespace geo {

class IdleDetector {
public:
    explicit IdleDetector(DB& db) : db_(db) {}

    bool enabled = true;
    I thresholdSeconds = 300; // 5 minutes
    bool autoPause = false;

    // Platform idle duration in seconds (GetLastInputInfo on Windows, 0 on non-Windows)
    I systemIdleSeconds() const;

    I recordEvent(const IdleEvent& ev);
    void updateAction(I eventId, const S& action);
    std::vector<IdleEvent> list(I startUtc = 0, I endUtc = 0, I employeeId = 0);
    I totalIdleSeconds(I startUtc, I endUtc, I employeeId = 0);

private:
    DB& db_;
};

class ActivityMonitor {
public:
    explicit ActivityMonitor(DB& db) : db_(db) {}

    // Disabled by default; requires explicit employee consent
    bool isConsented() const;
    void setConsent(bool consented);
    bool isEnabled() const;
    void setEnabled(bool enabled);

    void setAppCategory(const S& executableName, const S& category);
    S getAppCategory(const S& executableName) const;
    void addExclusion(const S& executableName);
    void removeExclusion(const S& executableName);
    bool isExcluded(const S& executableName) const;
    std::vector<S> listExclusions() const;

    // Samples foreground executable name (never window contents/keystrokes)
    S detectForegroundExecutable() const;
    void pollTick(I sessionId, I employeeId, bool sessionActive, I intervalSeconds);

    I recordActivity(const AppActivityRecord& rec);
    std::vector<AppActivityRecord> list(I startUtc = 0, I endUtc = 0, I employeeId = 0);
    std::vector<std::pair<S, I>> summarizeByApp(I startUtc, I endUtc, I employeeId = 0);
    std::vector<std::pair<S, I>> summarizeByCategory(I startUtc, I endUtc, I employeeId = 0);

private:
    DB& db_;
    S lastExe_;
    I lastSampleUtc_ = 0;
};

class ScreenshotManager {
public:
    explicit ScreenshotManager(DB& db, const S& storageDir);

    // Disabled by default; requires explicit employee consent
    bool isConsented() const;
    void setConsent(bool consented);
    bool isEnabled() const;
    void setEnabled(bool enabled);

    int intervalSeconds = 600;
    bool randomizeInterval = false;
    int jpegQuality = 75;
    bool blurEnabled = false;
    bool multiMonitor = false;
    I storageLimitMB = 500;
    int retentionDays = 30;

    // Captures screenshot using Win32 GDI/GDI+ (no-op returning false on non-Windows)
    bool captureNow(I sessionId, I employeeId, I projectId, S* outPath = nullptr);
    int nextIntervalSeconds() const;

    std::vector<ScreenshotRecord> list(I startUtc = 0, I endUtc = 0, I employeeId = 0);
    bool deleteScreenshot(I id);
    int enforceRetention();

    S storageDir() const { return storageDir_; }

private:
    DB& db_;
    S storageDir_;
};

} // namespace geo
