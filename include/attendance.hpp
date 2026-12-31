#pragma once

#include "core.hpp"
#include "models.hpp"

namespace geo {

class AttendanceManager {
public:
    explicit AttendanceManager(DB& db) : db_(db) {}

    I saveSchedule(const WorkSchedule& s);
    WorkSchedule getScheduleForEmployee(I employeeId);

    I clockIn(I employeeId, I nowUtc = 0, const S& notes = "");
    I clockOut(I employeeId, I nowUtc = 0, const S& notes = "");
    std::vector<AttendanceRecord> list(I employeeId = 0, const S& startDate = "", const S& endDate = "");

    I addHoliday(const HolidayRecord& h);
    void deleteHoliday(I id);
    std::vector<HolidayRecord> listHolidays();
    bool isHoliday(const S& ymd) const;

    // Work streak: consecutive days meeting daily target seconds
    int computeWorkStreak(I employeeId, I dailyTargetSeconds, I asOfUtc = 0);

    // Format current time for common timezones (uses fixed offsets or Windows dynamic timezone API)
    static S formatTimezoneClock(I utcEpoch, const S& tzName);
    static int utcOffsetMinutes(const S& tzName, I utcEpoch);

private:
    DB& db_;
};

} // namespace geo
