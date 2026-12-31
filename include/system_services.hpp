#pragma once

#include "core.hpp"
#include "models.hpp"
#include <unordered_map>

namespace geo {

class SettingsManager {
public:
    explicit SettingsManager(DB& db) : db_(db) {}

    S get(const S& key, const S& fallback = "") const;
    void set(const S& key, const S& value);
    bool getBool(const S& key, bool fallback = false) const;
    void setBool(const S& key, bool value);
    I getInt(const S& key, I fallback = 0) const;
    void setInt(const S& key, I value);

    std::vector<std::pair<S, S>> getAll() const;
    bool exportJson(const S& filePath) const;
    bool importJson(const S& filePath);

    // Windows auto-startup registry toggle (disabled by default; safe no-op on non-Windows)
    static bool setWindowsAutoStart(bool enable, const S& exePath);
    static bool isWindowsAutoStartEnabled();

private:
    DB& db_;
};

class NotificationManager {
public:
    explicit NotificationManager(DB& db) : db_(db) {}

    bool visualEnabled = true;
    bool soundEnabled = true;
    int cooldownSeconds = 60;

    // Deduplicated notification trigger; returns true if fired (false if suppressed by cooldown)
    bool notify(const S& category, const S& title, const S& message);
    std::vector<std::vector<S>> listRecent(int limit = 100);
    void clearHistory();

private:
    DB& db_;
    std::unordered_map<S, I> lastFiredUtc_;
};

class BackupManager {
public:
    BackupManager(DB& db, const S& backupDir);

    BackupRecord createBackup(const S& type = "manual", const S& customPath = "");
    bool validateBackup(const S& backupPath, S* outError = nullptr) const;
    bool restoreBackup(const S& backupPath, S* outSafetyPath = nullptr, S* outError = nullptr);
    int enforceRetention(int maxKeepCount, int maxAgeDays);
    std::vector<BackupRecord> listBackups() const;

    // Full JSON data export/import (schema validated)
    bool exportAllDataJson(const S& filePath) const;
    bool importAllDataJson(const S& filePath, S* outError = nullptr);

private:
    DB& db_;
    S backupDir_;
};

class DiagnosticsManager {
public:
    explicit DiagnosticsManager(const S& rootDir);

    void log(const S& level, const S& component, const S& message);
    void info(const S& component, const S& message)  { log("INFO", component, message); }
    void warn(const S& component, const S& message)  { log("WARN", component, message); }
    void error(const S& component, const S& message) { log("ERROR", component, message); }

    S currentLogPath() const;
    S readRecentLogs(int maxLines = 200) const;
    int enforceLogRetention(int maxAgeDays = 30);

    StorageSummary computeStorageSummary(const S& dbPath,
                                         const S& screenshotsDir,
                                         const S& backupsDir,
                                         const S& exportsDir) const;

private:
    S logsDir_;
    mutable std::mutex mtx_;
};

} // namespace geo
