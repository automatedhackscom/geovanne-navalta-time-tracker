#pragma once

#include "core.hpp"

namespace geo {

struct PomodoroTimer {
    enum Phase { Idle = 0, Focus = 1, ShortBreak = 2, LongBreak = 3 };
    Phase phase = Idle;
    int focusMinutes = 25;
    int shortBreakMinutes = 5;
    int longBreakMinutes = 15;
    int sessionsBeforeLong = 4;
    int completedFocusSessions = 0;
    I phaseStartMonoMs = 0;
    I phaseDurationMs = 0;

    void startFocus();
    void startBreak();
    void stop();
    // Returns true if the current phase just completed
    bool tick();
    I remainingSeconds() const;
    const char* phaseName() const;
};

} // namespace geo
