#include "attendance.hpp"
#include <algorithm>
#include <cstdio>

namespace geo {

static int parseHmMinutes(const S& hhmm, int fallback = 0) {
    auto parts = split(trim(hhmm), ':');
    if (parts.size() < 2) return fallback;
    int h = static_cast<int>(parseLongSafe(parts[0], -1));
    int m = static_cast<int>(parseLongSafe(parts[1], -1));
    if (h < 0 || h > 23 || m < 0 || m > 59) return fallback;
    return h * 60 + m;
}

I AttendanceManager::saveSchedule(const WorkSchedule& s) {
    if (s.employeeId <= 0) throw std::runtime_error("Valid employee required for schedule");
    auto existing = db_.query("SELECT id FROM work_schedules WHERE employee_id=? LIMIT 1",
                              {std::to_string(s.employeeId)});
    int startMin = parseHmMinutes(s.shiftStart, 540);
    int endMin = parseHmMinutes(s.shiftEnd, 1020);
    bool isOvernight = s.overnight || (endMin <= startMin);

    if (!existing.empty()) {
        I id = parseLongSafe(existing[0][0]);
        db_.run("UPDATE work_schedules SET name=?,work_days=?,shift_start=?,shift_end=?,"
                "overnight=?,flexible=?,scheduled_break_min=?,daily_target_sec=?,"
                "weekly_target_sec=?,timezone=? WHERE id=?",
                {s.name, s.workDays, s.shiftStart, s.shiftEnd,
                 isOvernight ? "1" : "0", s.flexible ? "1" : "0",
                 std::to_string(s.scheduledBreakMinutes),
                 std::to_string(s.dailyTargetSeconds),
                 std::to_string(s.weeklyTargetSeconds),
                 s.timezone, std::to_string(id)});
        return id;
    }
    db_.run("INSERT INTO work_schedules(employee_id,name,work_days,shift_start,shift_end,"
            "overnight,flexible,scheduled_break_min,daily_target_sec,weekly_target_sec,timezone) "
            "VALUES(?,?,?,?,?,?,?,?,?,?,?)",
            {std::to_string(s.employeeId), s.name, s.workDays, s.shiftStart, s.shiftEnd,
             isOvernight ? "1" : "0", s.flexible ? "1" : "0",
             std::to_string(s.scheduledBreakMinutes),
             std::to_string(s.dailyTargetSeconds),
             std::to_string(s.weeklyTargetSeconds), s.timezone});
    return db_.lastInsertId();
}

WorkSchedule AttendanceManager::getScheduleForEmployee(I employeeId) {
    auto rows = db_.query(
        "SELECT id,employee_id,name,work_days,shift_start,shift_end,overnight,flexible,"
        "scheduled_break_min,daily_target_sec,weekly_target_sec,timezone "
        "FROM work_schedules WHERE employee_id=? LIMIT 1",
        {std::to_string(employeeId)});
    WorkSchedule s;
    s.employeeId = employeeId;
    if (rows.empty()) return s;
    const auto& r = rows[0];
    s.id = parseLongSafe(r[0]);
    s.employeeId = parseLongSafe(r[1]);
    s.name = r[2];
    s.workDays = r[3];
    s.shiftStart = r[4];
    s.shiftEnd = r[5];
    s.overnight = parseLongSafe(r[6]) != 0;
    s.flexible = parseLongSafe(r[7]) != 0;
    s.scheduledBreakMinutes = parseLongSafe(r[8], 60);
    s.dailyTargetSeconds = parseLongSafe(r[9], 28800);
    s.weeklyTargetSeconds = parseLongSafe(r[10], 144000);
    s.timezone = r[11].empty() ? "Asia/Manila" : r[11];
    return s;
}

I AttendanceManager::clockIn(I employeeId, I nowUtc, const S& notes) {
    if (employeeId <= 0) throw std::runtime_error("Select an employee before clocking in");
    I now = nowUtc > 0 ? nowUtc : utcSeconds();
    S ymd = formatDateLocal(now);

    WorkSchedule sched = getScheduleForEmployee(employeeId);
    int lateMin = 0;
    S status = "present";
    if (isHoliday(ymd)) {
        status = "holiday";
    } else if (!sched.flexible) {
        std::tm lt = toLocalTm(now);
        int curMin = lt.tm_hour * 60 + lt.tm_min;
        int startMin = parseHmMinutes(sched.shiftStart, 540);
        if (curMin > startMin + 5) { // 5-minute grace window
            lateMin = curMin - startMin;
            status = "late";
        }
    }

    auto existing = db_.query(
        "SELECT id FROM attendance WHERE employee_id=? AND work_date=? AND clock_out_utc=0 LIMIT 1",
        {std::to_string(employeeId), ymd});
    if (!existing.empty()) {
        return parseLongSafe(existing[0][0]); // Already clocked in today
    }

    db_.run("INSERT INTO attendance(employee_id,work_date,clock_in_utc,clock_out_utc,"
            "worked_sec,late_min,early_out_min,status,notes) VALUES(?,?,?,0,0,?,0,?,?)",
            {std::to_string(employeeId), ymd, std::to_string(now),
             std::to_string(lateMin), status, notes});
    I id = db_.lastInsertId();
    db_.audit("CLOCK_IN", "attendance", id, "", status + " late=" + std::to_string(lateMin) + "m");
    return id;
}

I AttendanceManager::clockOut(I employeeId, I nowUtc, const S& notes) {
    if (employeeId <= 0) throw std::runtime_error("Select an employee before clocking out");
    I now = nowUtc > 0 ? nowUtc : utcSeconds();
    auto rows = db_.query(
        "SELECT id,work_date,clock_in_utc,late_min,status,notes FROM attendance "
        "WHERE employee_id=? AND clock_out_utc=0 ORDER BY clock_in_utc DESC LIMIT 1",
        {std::to_string(employeeId)});
    if (rows.empty()) {
        throw std::runtime_error("No open clock-in record found for this employee");
    }
    I id = parseLongSafe(rows[0][0]);
    I inUtc = parseLongSafe(rows[0][2]);
    I worked = std::max<I>(0, now - inUtc);
    int lateMin = static_cast<int>(parseLongSafe(rows[0][3]));
    S status = rows[0][4];
    S combinedNotes = rows[0][5];
    if (!notes.empty()) {
        combinedNotes = combinedNotes.empty() ? notes : (combinedNotes + " | " + notes);
    }

    WorkSchedule sched = getScheduleForEmployee(employeeId);
    int earlyMin = 0;
    if (!sched.flexible && !sched.overnight && status != "holiday") {
        std::tm lt = toLocalTm(now);
        int curMin = lt.tm_hour * 60 + lt.tm_min;
        int endMin = parseHmMinutes(sched.shiftEnd, 1020);
        if (curMin + 5 < endMin) {
            earlyMin = endMin - curMin;
            if (lateMin == 0) status = "early_out";
        }
    }

    db_.run("UPDATE attendance SET clock_out_utc=?,worked_sec=?,early_out_min=?,status=?,notes=? WHERE id=?",
            {std::to_string(now), std::to_string(worked), std::to_string(earlyMin),
             status, combinedNotes, std::to_string(id)});
    db_.audit("CLOCK_OUT", "attendance", id, "",
              "worked=" + formatDuration(worked) + " early=" + std::to_string(earlyMin) + "m");
    return id;
}

std::vector<AttendanceRecord> AttendanceManager::list(I employeeId, const S& startDate, const S& endDate) {
    S sql = "SELECT a.id,a.employee_id,COALESCE(e.name,''),a.work_date,a.clock_in_utc,"
            "a.clock_out_utc,a.worked_sec,a.late_min,a.early_out_min,a.status,a.notes "
            "FROM attendance a LEFT JOIN employees e ON e.id=a.employee_id WHERE 1=1";
    std::vector<S> args;
    if (employeeId > 0) { sql += " AND a.employee_id=?"; args.push_back(std::to_string(employeeId)); }
    if (!startDate.empty()) { sql += " AND a.work_date>=?"; args.push_back(startDate); }
    if (!endDate.empty()) { sql += " AND a.work_date<=?"; args.push_back(endDate); }
    sql += " ORDER BY a.work_date DESC, a.clock_in_utc DESC";
    std::vector<AttendanceRecord> out;
    for (const auto& r : db_.query(sql, args)) {
        AttendanceRecord a;
        a.id = parseLongSafe(r[0]);
        a.employeeId = parseLongSafe(r[1]);
        a.employeeName = r[2];
        a.workDate = r[3];
        a.clockInUtc = parseLongSafe(r[4]);
        a.clockOutUtc = parseLongSafe(r[5]);
        a.workedSeconds = parseLongSafe(r[6]);
        a.lateMinutes = static_cast<int>(parseLongSafe(r[7]));
        a.earlyOutMinutes = static_cast<int>(parseLongSafe(r[8]));
        a.status = r[9];
        a.notes = r[10];
        out.push_back(a);
    }
    return out;
}

I AttendanceManager::addHoliday(const HolidayRecord& h) {
    if (trim(h.holidayDate).empty() || trim(h.name).empty()) {
        throw std::runtime_error("Holiday date and name are required");
    }
    db_.run("INSERT OR REPLACE INTO holidays(holiday_date,name,is_day_off) VALUES(?,?,?)",
            {trim(h.holidayDate), trim(h.name), h.isDayOff ? "1" : "0"});
    return db_.lastInsertId();
}

void AttendanceManager::deleteHoliday(I id) {
    db_.run("DELETE FROM holidays WHERE id=?", {std::to_string(id)});
}

std::vector<HolidayRecord> AttendanceManager::listHolidays() {
    auto rows = db_.query("SELECT id,holiday_date,name,is_day_off FROM holidays ORDER BY holiday_date ASC");
    std::vector<HolidayRecord> out;
    for (const auto& r : rows) {
        HolidayRecord h;
        h.id = parseLongSafe(r[0]);
        h.holidayDate = r[1];
        h.name = r[2];
        h.isDayOff = parseLongSafe(r[3], 1) != 0;
        out.push_back(h);
    }
    return out;
}

bool AttendanceManager::isHoliday(const S& ymd) const {
    return !db_.query("SELECT 1 FROM holidays WHERE holiday_date=? AND is_day_off=1 LIMIT 1", {ymd}).empty();
}

int AttendanceManager::computeWorkStreak(I employeeId, I dailyTargetSeconds, I asOfUtc) {
    if (dailyTargetSeconds <= 0) return 0;
    I ref = asOfUtc > 0 ? asOfUtc : utcSeconds();
    std::tm lt = toLocalTm(ref);
    lt.tm_hour = 0; lt.tm_min = 0; lt.tm_sec = 0;
    I dayStart = fromLocalTm(lt);

    int streak = 0;
    for (int i = 0; i < 365; ++i) {
        I dStart = dayStart - static_cast<I>(i) * 86400;
        I dEnd = dStart + 86400;
        S sql = "SELECT COALESCE(SUM(seconds),0) FROM sessions WHERE started>=? AND started<?";
        std::vector<S> args = {std::to_string(dStart), std::to_string(dEnd)};
        if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
        auto r = db_.query(sql, args);
        I worked = r.empty() ? 0 : parseLongSafe(r[0][0]);
        if (worked >= dailyTargetSeconds) {
            streak++;
        } else if (i == 0) {
            // Today may still be in progress; check yesterday
            continue;
        } else {
            break;
        }
    }
    return streak;
}

// Helper for US DST (2nd Sunday in March to 1st Sunday in November)
static bool isUsDst(const std::tm& utcTm) {
    int m = utcTm.tm_mon + 1;
    if (m < 3 || m > 11) return false;
    if (m > 3 && m < 11) return true;
    int dow = utcTm.tm_wday; // 0=Sun
    int dom = utcTm.tm_mday;
    if (m == 3) return (dom - dow) >= 8;
    return (dom - dow) < 1;
}

int AttendanceManager::utcOffsetMinutes(const S& tzName, I utcEpoch) {
    S tz = toLower(trim(tzName));
    std::tm ut = toUtcTm(utcEpoch);
    if (tz == "utc" || tz == "gmt" || tz == "etc/utc") return 0;
    if (tz == "asia/manila" || tz == "pht" || tz == "pst_ph" || tz == "asia/singapore" || tz == "sgt") return 8 * 60;
    if (tz == "asia/tokyo" || tz == "jst") return 9 * 60;
    if (tz == "asia/kolkata" || tz == "ist") return 5 * 60 + 30;
    if (tz == "australia/sydney" || tz == "aest") return 10 * 60;
    if (tz == "europe/london" || tz == "bst") return (ut.tm_mon >= 3 && ut.tm_mon <= 9) ? 60 : 0;
    if (tz == "europe/berlin" || tz == "cet") return (ut.tm_mon >= 3 && ut.tm_mon <= 9) ? 120 : 60;
    if (tz == "america/new_york" || tz == "est" || tz == "edt") return isUsDst(ut) ? -4 * 60 : -5 * 60;
    if (tz == "america/chicago" || tz == "cst" || tz == "cdt") return isUsDst(ut) ? -5 * 60 : -6 * 60;
    if (tz == "america/denver" || tz == "mst" || tz == "mdt") return isUsDst(ut) ? -6 * 60 : -7 * 60;
    if (tz == "america/los_angeles" || tz == "pst" || tz == "pdt") return isUsDst(ut) ? -7 * 60 : -8 * 60;
    return 0;
}

S AttendanceManager::formatTimezoneClock(I utcEpoch, const S& tzName) {
    int offMin = utcOffsetMinutes(tzName, utcEpoch);
    I shifted = utcEpoch + static_cast<I>(offMin) * 60;
    std::tm t = toUtcTm(shifted);
    char buf[64];
    int absOff = offMin < 0 ? -offMin : offMin;
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d (UTC%c%02d:%02d)",
                  t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                  t.tm_hour, t.tm_min, t.tm_sec,
                  offMin >= 0 ? '+' : '-', absOff / 60, absOff % 60);
    return buf;
}

} // namespace geo
