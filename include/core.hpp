#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <sqlite3.h>

// Version metadata
#define GEO_APP_NAME        "Geo Time Tracker"
#define GEO_APP_VERSION     "1.1.0"
#define GEO_APP_EDITION     "Complete Professional Workforce & Productivity Edition"
#define GEO_APP_DEVELOPER   "Geovanne Navalta"
#define GEO_SCHEMA_VERSION  2

// Legacy v1 compatibility aliases preserved
using S = std::string;
using I = long long;

namespace geo {

// Time utilities (UTC epoch seconds and milliseconds)
inline I utcSeconds() {
    return std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

inline I utcMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

inline I monotonicMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline std::tm toUtcTm(I epochSec) {
    std::time_t tt = static_cast<std::time_t>(epochSec);
    std::tm out{};
#ifdef _WIN32
    gmtime_s(&out, &tt);
#else
    gmtime_r(&tt, &out);
#endif
    return out;
}

inline std::tm toLocalTm(I epochSec) {
    std::time_t tt = static_cast<std::time_t>(epochSec);
    std::tm out{};
#ifdef _WIN32
    localtime_s(&out, &tt);
#else
    localtime_r(&tt, &out);
#endif
    return out;
}

inline I fromUtcTm(std::tm t) {
#ifdef _WIN32
    return static_cast<I>(_mkgmtime(&t));
#else
    return static_cast<I>(timegm(&t));
#endif
}

inline I fromLocalTm(std::tm t) {
    t.tm_isdst = -1;
    return static_cast<I>(std::mktime(&t));
}

inline S formatDateTimeUtc(I epochSec) {
    if (epochSec <= 0) return "";
    std::tm t = toUtcTm(epochSec);
    char buf[80];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
        t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
        t.tm_hour, t.tm_min, t.tm_sec);
    return buf;
}

inline S formatDateTimeLocal(I epochSec) {
    if (epochSec <= 0) return "";
    std::tm t = toLocalTm(epochSec);
    char buf[80];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
        t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
        t.tm_hour, t.tm_min, t.tm_sec);
    return buf;
}

inline S formatDateLocal(I epochSec) {
    if (epochSec <= 0) return "";
    std::tm t = toLocalTm(epochSec);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
        t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return buf;
}

inline S formatDateUtc(I epochSec) {
    if (epochSec <= 0) return "";
    std::tm t = toUtcTm(epochSec);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
        t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return buf;
}

inline S formatDuration(I seconds) {
    if (seconds < 0) seconds = 0;
    I h = seconds / 3600;
    I m = (seconds / 60) % 60;
    I s = seconds % 60;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld", h, m, s);
    return buf;
}

inline S formatDurationHm(I seconds) {
    if (seconds < 0) seconds = 0;
    I h = seconds / 3600;
    I m = (seconds / 60) % 60;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%lldh %02lldm", h, m);
    return buf;
}

// String utilities
inline S trim(const S& s) {
    auto b = s.find_first_not_of(" \t\r\n");
    if (b == S::npos) return "";
    auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

inline S toLower(S s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return s;
}

inline S toUpper(S s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

inline std::vector<S> split(const S& s, char delim) {
    std::vector<S> out;
    std::stringstream ss(s);
    S item;
    while (std::getline(ss, item, delim)) {
        out.push_back(item);
    }
    return out;
}

inline I parseLongSafe(const S& s, I fallback = 0) {
    try {
        S t = trim(s);
        if (t.empty()) return fallback;
        size_t idx = 0;
        I v = std::stoll(t, &idx);
        return idx == t.size() ? v : fallback;
    } catch (...) {
        return fallback;
    }
}

inline double parseDoubleSafe(const S& s, double fallback = 0.0) {
    try {
        S t = trim(s);
        if (t.empty()) return fallback;
        size_t idx = 0;
        double v = std::stod(t, &idx);
        return idx == t.size() ? v : fallback;
    } catch (...) {
        return fallback;
    }
}

inline S escapeHtml(const S& s) {
    S out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += c; break;
        }
    }
    return out;
}

inline int currencyDecimals(const S& code) {
    S c = toUpper(trim(code));
    if (c == "JPY" || c == "KRW" || c == "VND") return 0;
    if (c == "BHD" || c == "KWD" || c == "OMR") return 3;
    return 2;
}

inline I currencyScale(const S& code) {
    int dec = currencyDecimals(code);
    I s = 1;
    for (int i = 0; i < dec; ++i) s *= 10;
    return s;
}

inline S formatMoney(I minorUnits, const S& code) {
    S c = toUpper(trim(code));
    if (c.empty()) c = "USD";
    bool neg = minorUnits < 0;
    I absVal = neg ? -minorUnits : minorUnits;
    int dec = currencyDecimals(c);
    I scale = currencyScale(c);
    I major = absVal / scale;
    I frac = absVal % scale;

    S majStr = std::to_string(major);
    S grouped;
    for (size_t i = 0; i < majStr.size(); ++i) {
        if (i > 0 && (majStr.size() - i) % 3 == 0) grouped += ',';
        grouped += majStr[i];
    }
    char buf[128];
    if (dec == 0) {
        std::snprintf(buf, sizeof(buf), "%s%s %s", neg ? "-" : "", c.c_str(), grouped.c_str());
    } else if (dec == 2) {
        std::snprintf(buf, sizeof(buf), "%s%s %s.%02lld", neg ? "-" : "", c.c_str(), grouped.c_str(), frac);
    } else {
        std::snprintf(buf, sizeof(buf), "%s%s %s.%03lld", neg ? "-" : "", c.c_str(), grouped.c_str(), frac);
    }
    return buf;
}

} // namespace geo

// Legacy v1 inline helper
inline I utc() { return geo::utcSeconds(); }

// Thread-safe SQLite wrapper (preserves v1 DB API)
struct DB {
    sqlite3* p = nullptr;
    mutable std::recursive_mutex mtx;
    S dbPath;

    explicit DB(const S& path);
    ~DB();
    DB(const DB&) = delete;
    DB& operator=(const DB&) = delete;

    void exec(const S& sql);
    void run(const S& sql, const std::vector<S>& args = {});
    std::vector<std::vector<S>> query(const S& sql, const std::vector<S>& args = {});
    I lastInsertId() const;
    I changes() const;
    void beginImmediate();
    void commit();
    void rollback() noexcept;
    S integrityCheck();
    int schemaVersion();
    void migrate();
    void audit(const S& action, const S& entityType, I entityId,
               const S& oldVal, const S& newVal, const S& detail = "");
};

// Millisecond-precision tracking state machine (preserves v1 Timer API)
struct Timer {
    enum State { Stopped = 0, Working = 1, Paused = 2, PaidBreak = 3, UnpaidBreak = 4 };
    State state = Stopped;
    bool paidBreaksCountAsBillable = true;

    // Accumulated durations in milliseconds (eliminates v1 fractional-second truncation)
    I totalMs = 0;
    I paidMs = 0;
    I breakMs = 0;
    I paidBreakMs = 0;
    I unpaidBreakMs = 0;
    I pausedMs = 0;
    I idleMs = 0;

    // Legacy v1 seconds snapshots (updated on change)
    I total = 0;
    I paid = 0;
    I breaks = 0;

    // Monotonic & wall-clock anchors for sleep/resume and clock-change detection
    using Clock = std::chrono::steady_clock;
    Clock::time_point mark = Clock::now();
    I wallMarkMs = geo::utcMillis();
    I lastWallCheckMs = geo::utcMillis();
    I lastMonoCheckMs = geo::monotonicMillis();
    I clockDriftDetectedMs = 0;
    bool sleepDetected = false;
    bool clockJumpDetected = false;

    void change(State next);
    void reset();
    void restoreFromMs(State s, I totMs, I pdMs, I brMs, I pbMs, I ubMs, I psMs, I idlMs);

    I currentDeltaMs() const;
    I elapsedMs() const;
    I billableMs() const;
    I breakTimeMs() const;
    I paidBreakTimeMs() const;
    I unpaidBreakTimeMs() const;
    I pausedTimeMs() const;
    I idleTimeMs() const;

    // Seconds API (rounded down accurately from accumulated ms only at output)
    I elapsed() const;
    I billable() const;
    I breakTime() const;

    // Add or discard idle time safely without double deduction
    void recordIdleMs(I ms, bool deductFromBillable);
    // Check for Windows sleep/resume or wall-clock jump; returns true if anomaly detected
    bool checkClockAndSleepAnomaly(I thresholdMs = 30000);
    void clearAnomalies();

    static const char* stateName(State s);
};

// Legacy v1 global functions preserved
I earnings(I seconds, I rate);
S csv(S s);
S json(S s);
void backup(DB& db, const S& path);
S duration(I seconds);
