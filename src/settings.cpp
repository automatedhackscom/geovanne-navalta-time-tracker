#include "system_services.hpp"
#include <fstream>
#include <regex>

#ifdef _WIN32
#include <windows.h>
#endif

namespace geo {

S SettingsManager::get(const S& key, const S& fallback) const {
    auto r = db_.query("SELECT value FROM settings WHERE key=? LIMIT 1", {key});
    return r.empty() ? fallback : r[0][0];
}

void SettingsManager::set(const S& key, const S& value) {
    db_.run("INSERT OR REPLACE INTO settings(key,value) VALUES(?,?)", {key, value});
}

bool SettingsManager::getBool(const S& key, bool fallback) const {
    S v = toLower(trim(get(key, fallback ? "1" : "0")));
    return v == "1" || v == "true" || v == "yes";
}

void SettingsManager::setBool(const S& key, bool value) {
    set(key, value ? "1" : "0");
}

I SettingsManager::getInt(const S& key, I fallback) const {
    return parseLongSafe(get(key, std::to_string(fallback)), fallback);
}

void SettingsManager::setInt(const S& key, I value) {
    set(key, std::to_string(value));
}

std::vector<std::pair<S, S>> SettingsManager::getAll() const {
    std::vector<std::pair<S, S>> out;
    for (const auto& r : db_.query("SELECT key,value FROM settings ORDER BY key ASC")) {
        out.emplace_back(r[0], r[1]);
    }
    return out;
}

bool SettingsManager::exportJson(const S& filePath) const {
    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;
    auto all = getAll();
    f << "{\n  \"geo_time_tracker_settings_version\": 1,\n  \"settings\": {\n";
    for (size_t i = 0; i < all.size(); ++i) {
        if (i > 0) f << ",\n";
        f << "    " << json(all[i].first) << ": " << json(all[i].second);
    }
    f << "\n  }\n}\n";
    f.close();
    return static_cast<bool>(f);
}

bool SettingsManager::importJson(const S& filePath) {
    std::ifstream f(filePath, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    S content = ss.str();
    if (content.size() > 1024 * 1024) return false; // 1MB safety limit
    if (content.find("geo_time_tracker_settings_version") == S::npos) return false;

    std::regex kvRe("\"([^\"\\\\]+)\"\\s*:\\s*\"([^\"\\\\]*)\"");
    auto begin = std::sregex_iterator(content.begin(), content.end(), kvRe);
    auto end = std::sregex_iterator();
    int count = 0;
    db_.beginImmediate();
    try {
        for (auto it = begin; it != end; ++it) {
            S k = (*it)[1].str();
            S v = (*it)[2].str();
            if (k == "geo_time_tracker_settings_version" || k == "settings") continue;
            // Safety: never auto-enable monitoring consent via imported settings file
            if (k == "activity_consent" || k == "activity_enabled" ||
                k == "screenshot_consent" || k == "screenshot_enabled") {
                continue;
            }
            set(k, v);
            count++;
        }
        db_.commit();
    } catch (...) {
        db_.rollback();
        return false;
    }
    db_.audit("IMPORT", "settings", 0, "", "Imported " + std::to_string(count) + " keys");
    return count > 0;
}

bool SettingsManager::setWindowsAutoStart(bool enable, const S& exePath) {
#ifdef _WIN32
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        int n = MultiByteToWideChar(CP_UTF8, 0, exePath.data(), static_cast<int>(exePath.size()), nullptr, 0);
        std::wstring w(n, 0);
        MultiByteToWideChar(CP_UTF8, 0, exePath.data(), static_cast<int>(exePath.size()), w.data(), n);
        std::wstring cmd = L"\"" + w + L"\"";
        ok = RegSetValueExW(hKey, L"GeoTimeTracker", 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    } else {
        LSTATUS rc = RegDeleteValueW(hKey, L"GeoTimeTracker");
        ok = (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    return ok;
#else
    (void)enable; (void)exePath;
    return false;
#endif
}

bool SettingsManager::isWindowsAutoStartEnabled() {
#ifdef _WIN32
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    bool exists = RegQueryValueExW(hKey, L"GeoTimeTracker", nullptr, &type, nullptr, &size) == ERROR_SUCCESS;
    RegCloseKey(hKey);
    return exists;
#else
    return false;
#endif
}

} // namespace geo
