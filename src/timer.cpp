#include "core.hpp"
#include "timer.hpp"
#include <algorithm>
#include <cmath>

I Timer::currentDeltaMs() const {
    if (state == Stopped) return 0;
    I d = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - mark).count();
    return d > 0 ? d : 0;
}

void Timer::change(State next) {
    I d = currentDeltaMs();
    switch (state) {
        case Working:
            totalMs += d;
            paidMs += d;
            break;
        case PaidBreak:
            breakMs += d;
            paidBreakMs += d;
            if (paidBreaksCountAsBillable) {
                totalMs += d;
                paidMs += d;
            }
            break;
        case UnpaidBreak:
            breakMs += d;
            unpaidBreakMs += d;
            break;
        case Paused:
            pausedMs += d;
            break;
        case Stopped:
            break;
    }
    // Keep legacy v1 seconds snapshots synchronized accurately from ms totals
    total = totalMs / 1000;
    paid = paidMs / 1000;
    breaks = breakMs / 1000;

    mark = Clock::now();
    wallMarkMs = geo::utcMillis();
    state = next;
}

void Timer::reset() {
    state = Stopped;
    totalMs = paidMs = breakMs = paidBreakMs = unpaidBreakMs = pausedMs = idleMs = 0;
    total = paid = breaks = 0;
    mark = Clock::now();
    wallMarkMs = geo::utcMillis();
    lastWallCheckMs = wallMarkMs;
    lastMonoCheckMs = geo::monotonicMillis();
    clockDriftDetectedMs = 0;
    sleepDetected = false;
    clockJumpDetected = false;
}

void Timer::restoreFromMs(State s, I totMs, I pdMs, I brMs, I pbMs, I ubMs, I psMs, I idlMs) {
    state = s;
    totalMs = std::max<I>(0, totMs);
    paidMs = std::max<I>(0, pdMs);
    breakMs = std::max<I>(0, brMs);
    paidBreakMs = std::max<I>(0, pbMs);
    unpaidBreakMs = std::max<I>(0, ubMs);
    pausedMs = std::max<I>(0, psMs);
    idleMs = std::max<I>(0, idlMs);
    total = totalMs / 1000;
    paid = paidMs / 1000;
    breaks = breakMs / 1000;
    mark = Clock::now();
    wallMarkMs = geo::utcMillis();
    lastWallCheckMs = wallMarkMs;
    lastMonoCheckMs = geo::monotonicMillis();
}

I Timer::elapsedMs() const {
    I d = currentDeltaMs();
    if (state == Working || (state == PaidBreak && paidBreaksCountAsBillable)) {
        return totalMs + d;
    }
    return totalMs;
}

I Timer::billableMs() const {
    I d = currentDeltaMs();
    if (state == Working || (state == PaidBreak && paidBreaksCountAsBillable)) {
        return paidMs + d;
    }
    return paidMs;
}

I Timer::breakTimeMs() const {
    I d = currentDeltaMs();
    if (state == PaidBreak || state == UnpaidBreak) return breakMs + d;
    return breakMs;
}

I Timer::paidBreakTimeMs() const {
    I d = currentDeltaMs();
    return (state == PaidBreak) ? (paidBreakMs + d) : paidBreakMs;
}

I Timer::unpaidBreakTimeMs() const {
    I d = currentDeltaMs();
    return (state == UnpaidBreak) ? (unpaidBreakMs + d) : unpaidBreakMs;
}

I Timer::pausedTimeMs() const {
    I d = currentDeltaMs();
    return (state == Paused) ? (pausedMs + d) : pausedMs;
}

I Timer::idleTimeMs() const {
    return idleMs;
}

I Timer::elapsed() const {
    return elapsedMs() / 1000;
}

I Timer::billable() const {
    return billableMs() / 1000;
}

I Timer::breakTime() const {
    return breakTimeMs() / 1000;
}

void Timer::recordIdleMs(I ms, bool deductFromBillable) {
    if (ms <= 0) return;
    // Flush current running slice first so we don't double-deduct or lose precision
    State cur = state;
    if (cur != Stopped) {
        change(cur);
    }
    idleMs += ms;
    if (deductFromBillable) {
        // Clamp so we never deduct below 0 (prevents double deduction)
        I deduct = std::min(ms, totalMs);
        totalMs = std::max<I>(0, totalMs - deduct);
        paidMs = std::max<I>(0, paidMs - std::min(ms, paidMs));
        total = totalMs / 1000;
        paid = paidMs / 1000;
    }
}

bool Timer::checkClockAndSleepAnomaly(I thresholdMs) {
    I nowWall = geo::utcMillis();
    I nowMono = geo::monotonicMillis();
    I dWall = nowWall - lastWallCheckMs;
    I dMono = nowMono - lastMonoCheckMs;
    lastWallCheckMs = nowWall;
    lastMonoCheckMs = nowMono;

    I drift = dWall - dMono;
    if (std::llabs(drift) > thresholdMs) {
        clockDriftDetectedMs = drift;
        if (drift > thresholdMs && dMono >= 0 && dMono < thresholdMs) {
            // Wall clock jumped forward while monotonic clock did not advance much -> sleep or manual clock jump
            sleepDetected = true;
        } else {
            clockJumpDetected = true;
        }
        return true;
    }
    return false;
}

void Timer::clearAnomalies() {
    sleepDetected = false;
    clockJumpDetected = false;
    clockDriftDetectedMs = 0;
}

const char* Timer::stateName(State s) {
    switch (s) {
        case Stopped:     return "Stopped";
        case Working:     return "Working";
        case Paused:      return "Paused";
        case PaidBreak:   return "Paid Break";
        case UnpaidBreak: return "Unpaid Break";
        default:          return "Unknown";
    }
}

namespace geo {

void PomodoroTimer::startFocus() {
    phase = Focus;
    phaseStartMonoMs = monotonicMillis();
    phaseDurationMs = static_cast<I>(focusMinutes) * 60 * 1000;
}

void PomodoroTimer::startBreak() {
    bool isLong = (completedFocusSessions > 0 &&
                   sessionsBeforeLong > 0 &&
                   (completedFocusSessions % sessionsBeforeLong == 0));
    phase = isLong ? LongBreak : ShortBreak;
    phaseStartMonoMs = monotonicMillis();
    phaseDurationMs = static_cast<I>(isLong ? longBreakMinutes : shortBreakMinutes) * 60 * 1000;
}

void PomodoroTimer::stop() {
    phase = Idle;
    phaseStartMonoMs = 0;
    phaseDurationMs = 0;
}

bool PomodoroTimer::tick() {
    if (phase == Idle) return false;
    I elapsed = monotonicMillis() - phaseStartMonoMs;
    if (elapsed >= phaseDurationMs) {
        if (phase == Focus) {
            completedFocusSessions++;
        }
        return true;
    }
    return false;
}

I PomodoroTimer::remainingSeconds() const {
    if (phase == Idle) return 0;
    I remMs = phaseDurationMs - (monotonicMillis() - phaseStartMonoMs);
    return remMs > 0 ? (remMs + 999) / 1000 : 0;
}

const char* PomodoroTimer::phaseName() const {
    switch (phase) {
        case Idle:       return "Idle";
        case Focus:      return "Focus";
        case ShortBreak: return "Short Break";
        case LongBreak:  return "Long Break";
        default:         return "Idle";
    }
}

} // namespace geo
