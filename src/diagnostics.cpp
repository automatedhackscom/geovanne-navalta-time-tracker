#include "system_services.hpp"
#include <deque>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace geo {

DiagnosticsManager::DiagnosticsManager(const S& rootDir)
    : logsDir_((fs::path(rootDir) / "logs").string()) {
    std::error_code ec;
    fs::create_directories(fs::path(logsDir_), ec);
}

S DiagnosticsManager::currentLogPath() const {
    return (fs::path(logsDir_) / ("geotimetracker_" + formatDateLocal(utcSeconds()) + ".log")).string();
}

void DiagnosticsManager::log(const S& level, const S& component, const S& message) {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ofstream f(currentLogPath(), std::ios::app | std::ios::binary);
    if (!f) return;
    f << "[" << formatDateTimeLocal(utcSeconds()) << "] [" << level << "] ["
      << component << "] " << message << "\r\n";
}

S DiagnosticsManager::readRecentLogs(int maxLines) const {
    std::lock_guard<std::mutex> lock(mtx_);
    std::ifstream f(currentLogPath(), std::ios::binary);
    if (!f) return "(No diagnostic log entries for today yet.)";
    std::deque<S> lines;
    S line;
    while (std::getline(f, line)) {
        lines.push_back(line);
        if (static_cast<int>(lines.size()) > maxLines) lines.pop_front();
    }
    std::ostringstream os;
    for (const auto& l : lines) os << l << "\r\n";
    return os.str();
}

int DiagnosticsManager::enforceLogRetention(int maxAgeDays) {
    std::lock_guard<std::mutex> lock(mtx_);
    int removed = 0;
    auto now = fs::file_time_type::clock::now();
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::path(logsDir_), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        auto age = std::chrono::duration_cast<std::chrono::hours>(now - entry.last_write_time(ec)).count();
        if (age > static_cast<long long>(maxAgeDays) * 24) {
            if (fs::remove(entry.path(), ec)) removed++;
        }
    }
    return removed;
}

static std::pair<I, I> dirStats(const S& dirPath) {
    I bytes = 0, count = 0;
    std::error_code ec;
    if (!fs::exists(fs::path(dirPath), ec)) return {0, 0};
    for (const auto& entry : fs::directory_iterator(fs::path(dirPath), ec)) {
        if (entry.is_regular_file(ec)) {
            bytes += static_cast<I>(entry.file_size(ec));
            count++;
        }
    }
    return {bytes, count};
}

StorageSummary DiagnosticsManager::computeStorageSummary(const S& dbPath,
                                                         const S& screenshotsDir,
                                                         const S& backupsDir,
                                                         const S& exportsDir) const {
    StorageSummary s;
    std::error_code ec;
    if (fs::exists(fs::path(dbPath), ec)) {
        s.databaseBytes = static_cast<I>(fs::file_size(fs::path(dbPath), ec));
    }
    auto scr = dirStats(screenshotsDir);
    s.screenshotsBytes = scr.first;
    s.screenshotCount = scr.second;
    auto bk = dirStats(backupsDir);
    s.backupsBytes = bk.first;
    s.backupCount = bk.second;
    auto ex = dirStats(exportsDir);
    s.exportsBytes = ex.first;
    auto lg = dirStats(logsDir_);
    s.logsBytes = lg.first;
    s.logFileCount = lg.second;
    return s;
}

} // namespace geo
