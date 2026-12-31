#include "system_services.hpp"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

namespace geo {

bool NotificationManager::notify(const S& category, const S& title, const S& message) {
    I now = utcSeconds();
    S key = category + "|" + title;
    auto it = lastFiredUtc_.find(key);
    if (it != lastFiredUtc_.end() && (now - it->second) < cooldownSeconds) {
        return false; // Deduplicated: suppress repeated alert inside cooldown window
    }
    lastFiredUtc_[key] = now;
    db_.run("INSERT INTO notifications(created_utc,category,title,message) VALUES(?,?,?,?)",
            {std::to_string(now), category, title, message});
#ifdef _WIN32
    if (soundEnabled) {
        MessageBeep(MB_ICONINFORMATION);
    }
#endif
    return true;
}

std::vector<std::vector<S>> NotificationManager::listRecent(int limit) {
    return db_.query(
        "SELECT id,datetime(created_utc,'unixepoch','localtime'),category,title,message "
        "FROM notifications ORDER BY id DESC LIMIT ?",
        {std::to_string(std::max(1, limit))});
}

void NotificationManager::clearHistory() {
    db_.run("DELETE FROM notifications");
}

} // namespace geo
