#include "managers.hpp"
#include <algorithm>
#include <fstream>
#include <map>

namespace geo {

static WorkSession sessionFromRow(const std::vector<S>& r) {
    WorkSession s;
    s.id = parseLongSafe(r[0]);
    s.employeeId = parseLongSafe(r[1]);
    s.employeeName = r[2];
    s.projectId = parseLongSafe(r[3]);
    s.projectName = r[4];
    s.clientId = parseLongSafe(r[5]);
    s.clientName = r[6];
    s.taskId = parseLongSafe(r[7]);
    s.taskName = r[8];
    s.startedUtc = parseLongSafe(r[9]);
    s.endedUtc = parseLongSafe(r[10]);
    s.checkpointUtc = parseLongSafe(r[11]);
    s.seconds = parseLongSafe(r[12]);
    s.paidSeconds = parseLongSafe(r[13]);
    s.breakSeconds = parseLongSafe(r[14]);
    s.paidBreakSeconds = parseLongSafe(r[15]);
    s.unpaidBreakSeconds = parseLongSafe(r[16]);
    s.pausedSeconds = parseLongSafe(r[17]);
    s.idleSeconds = parseLongSafe(r[18]);
    s.elapsedMs = parseLongSafe(r[19]);
    s.paidMs = parseLongSafe(r[20]);
    s.breakMs = parseLongSafe(r[21]);
    s.billable = parseLongSafe(r[22], 1) != 0;
    s.rateMinor = parseLongSafe(r[23]);
    s.currency = r[24].empty() ? "USD" : r[24];
    s.notes = r[25];
    s.description = r[26];
    s.tags = r[27];
    s.status = r[28].empty() ? "stopped" : r[28];
    s.approvalStatus = r[29].empty() ? "draft" : r[29];
    s.isManual = parseLongSafe(r[30]) != 0;
    s.createdAt = parseLongSafe(r[31]);
    s.updatedAt = parseLongSafe(r[32]);
    return s;
}

static const char* SESS_SELECT =
    "SELECT s.id,COALESCE(s.employee_id,0),COALESCE(e.name,''),"
    "COALESCE(s.project_id,0),COALESCE(p.name,''),"
    "COALESCE(p.client_id,0),COALESCE(c.name,''),"
    "COALESCE(s.task_id,0),COALESCE(t.name,''),"
    "s.started,COALESCE(s.ended,0),COALESCE(s.checkpoint_utc,0),"
    "COALESCE(s.seconds,0),COALESCE(s.paid,0),COALESCE(s.breaks,0),"
    "COALESCE(s.paid_breaks,0),COALESCE(s.unpaid_breaks,0),"
    "COALESCE(s.paused_sec,0),COALESCE(s.idle_sec,0),"
    "COALESCE(s.elapsed_ms,0),COALESCE(s.paid_ms,0),COALESCE(s.break_ms,0),"
    "COALESCE(s.billable,1),COALESCE(s.rate,0),COALESCE(s.currency,'USD'),"
    "COALESCE(s.notes,''),COALESCE(s.description,''),COALESCE(s.tags,''),"
    "COALESCE(s.status,'stopped'),COALESCE(s.approval_status,'draft'),"
    "COALESCE(s.is_manual,0),COALESCE(s.created_at,0),COALESCE(s.updated_at,0) "
    "FROM sessions s "
    "LEFT JOIN employees e ON e.id=s.employee_id "
    "LEFT JOIN projects p ON p.id=s.project_id "
    "LEFT JOIN clients c ON c.id=p.client_id "
    "LEFT JOIN tasks t ON t.id=s.task_id ";

bool SessionManager::hasActiveSession() {
    auto r = db_.query("SELECT 1 FROM sessions WHERE ended IS NULL LIMIT 1");
    return !r.empty();
}

WorkSession SessionManager::getActiveSession() {
    auto rows = db_.query(S(SESS_SELECT) + "WHERE s.ended IS NULL LIMIT 1");
    if (rows.empty()) return WorkSession{};
    return sessionFromRow(rows[0]);
}

bool SessionManager::hasOverlap(I employeeId, I startUtc, I endUtc, I excludeSessionId) {
    if (endUtc <= startUtc) return false;
    S sql = "SELECT 1 FROM sessions WHERE id<>? AND ended IS NOT NULL "
            "AND started < ? AND ended > ?";
    std::vector<S> args = {std::to_string(excludeSessionId),
                           std::to_string(endUtc), std::to_string(startUtc)};
    if (employeeId > 0) {
        sql += " AND employee_id=?";
        args.push_back(std::to_string(employeeId));
    }
    sql += " LIMIT 1";
    return !db_.query(sql, args).empty();
}

std::vector<WorkSession> SessionManager::findDuplicates(I employeeId, I windowSeconds) {
    SessionFilter f;
    f.employeeId = employeeId;
    f.limit = 1000;
    auto all = list(f);
    std::vector<WorkSession> dups;
    for (size_t i = 0; i < all.size(); ++i) {
        for (size_t j = i + 1; j < all.size(); ++j) {
            if (all[i].projectId == all[j].projectId &&
                all[i].taskId == all[j].taskId &&
                std::llabs(all[i].startedUtc - all[j].startedUtc) <= windowSeconds &&
                std::llabs(all[i].seconds - all[j].seconds) <= windowSeconds) {
                dups.push_back(all[j]);
            }
        }
    }
    return dups;
}

static S nullableFk(I id) {
    return id > 0 ? std::to_string(id) : "";
}

I SessionManager::startSession(I employeeId, I projectId, I taskId, bool billable,
                               I rateMinor, const S& currency, const S& notes,
                               const S& tags, const S& description) {
    if (hasActiveSession()) {
        throw std::runtime_error("An active timer session is already running. Stop it before starting a new one.");
    }
    I now = utcSeconds();
    db_.beginImmediate();
    try {
        S sql = "INSERT INTO sessions(employee_id,project_id,task_id,started,checkpoint_utc,"
                "seconds,paid,breaks,billable,rate,currency,notes,description,tags,"
                "status,approval_status,is_manual,created_at,updated_at) VALUES(";
        std::vector<S> args;
        auto pushFk = [&](I id) {
            if (id > 0) { sql += "?,"; args.push_back(std::to_string(id)); }
            else { sql += "NULL,"; }
        };
        pushFk(employeeId);
        pushFk(projectId);
        pushFk(taskId);
        sql += "?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
        args.push_back(std::to_string(now));
        args.push_back(std::to_string(now));
        args.push_back("0");
        args.push_back("0");
        args.push_back("0");
        args.push_back(billable ? "1" : "0");
        args.push_back(std::to_string(std::max<I>(0, rateMinor)));
        args.push_back(currency.empty() ? "USD" : toUpper(currency));
        args.push_back(notes);
        args.push_back(description);
        args.push_back(tags);
        args.push_back("working");
        args.push_back("draft");
        args.push_back("0");
        args.push_back(std::to_string(now));
        args.push_back(std::to_string(now));
        db_.run(sql, args);
        I id = db_.lastInsertId();
        db_.commit();
        db_.audit("START", "session", id, "", notes);
        return id;
    } catch (...) {
        db_.rollback();
        throw;
    }
}

void SessionManager::checkpoint(I sessionId, const Timer& timer, I checkpointUtc) {
    if (sessionId <= 0) return;
    I cp = checkpointUtc > 0 ? checkpointUtc : utcSeconds();
    S status = "working";
    switch (timer.state) {
        case Timer::Working:     status = "working"; break;
        case Timer::Paused:      status = "paused"; break;
        case Timer::PaidBreak:   status = "paid_break"; break;
        case Timer::UnpaidBreak: status = "unpaid_break"; break;
        case Timer::Stopped:     status = "stopped"; break;
    }
    db_.run(
        "UPDATE sessions SET checkpoint_utc=?,seconds=?,paid=?,breaks=?,paid_breaks=?,"
        "unpaid_breaks=?,paused_sec=?,idle_sec=?,elapsed_ms=?,paid_ms=?,break_ms=?,"
        "status=?,updated_at=? WHERE id=?",
        {std::to_string(cp),
         std::to_string(timer.elapsed()),
         std::to_string(timer.billable()),
         std::to_string(timer.breakTime()),
         std::to_string(timer.paidBreakTimeMs() / 1000),
         std::to_string(timer.unpaidBreakTimeMs() / 1000),
         std::to_string(timer.pausedTimeMs() / 1000),
         std::to_string(timer.idleTimeMs() / 1000),
         std::to_string(timer.elapsedMs()),
         std::to_string(timer.billableMs()),
         std::to_string(timer.breakTimeMs()),
         status, std::to_string(cp), std::to_string(sessionId)});
}

void SessionManager::stopSession(I sessionId, const Timer& timer, I endedUtc) {
    if (sessionId <= 0) return;
    I end = endedUtc > 0 ? endedUtc : utcSeconds();
    checkpoint(sessionId, timer, end);
    db_.run("UPDATE sessions SET ended=?, status='stopped', updated_at=? WHERE id=?",
            {std::to_string(end), std::to_string(end), std::to_string(sessionId)});
    db_.audit("STOP", "session", sessionId, "",
              "Duration " + formatDuration(timer.elapsed()) + ", Billable " + formatDuration(timer.billable()));
}

void SessionManager::recordBreak(I sessionId, I startedUtc, I endedUtc, bool paid) {
    if (sessionId <= 0 || endedUtc <= startedUtc) return;
    db_.run("INSERT INTO breaks(session_id,started_utc,ended_utc,duration_sec,paid) VALUES(?,?,?,?,?)",
            {std::to_string(sessionId), std::to_string(startedUtc), std::to_string(endedUtc),
             std::to_string(endedUtc - startedUtc), paid ? "1" : "0"});
}

void SessionManager::recordSegment(I sessionId, const S& state, I startedUtc, I endedUtc, bool billable) {
    if (sessionId <= 0 || endedUtc <= startedUtc) return;
    db_.run("INSERT INTO session_segments(session_id,state,started_utc,ended_utc,duration_sec,billable) "
            "VALUES(?,?,?,?,?,?)",
            {std::to_string(sessionId), state, std::to_string(startedUtc), std::to_string(endedUtc),
             std::to_string(endedUtc - startedUtc), billable ? "1" : "0"});
}

int SessionManager::recoverOrphanedSessions(std::vector<S>* recoveredSummaries) {
    auto orphans = db_.query(
        "SELECT id,started,COALESCE(checkpoint_utc,0),COALESCE(seconds,0),"
        "COALESCE(paused_sec,0),COALESCE(unpaid_breaks,0),COALESCE(notes,'') "
        "FROM sessions WHERE ended IS NULL");
    int count = 0;
    for (const auto& r : orphans) {
        I id = parseLongSafe(r[0]);
        I started = parseLongSafe(r[1]);
        I cp = parseLongSafe(r[2]);
        I secs = parseLongSafe(r[3]);
        I paused = parseLongSafe(r[4]);
        I unpaidBrk = parseLongSafe(r[5]);
        // Accurate wall-clock recovery end uses last persisted checkpoint when available,
        // falling back to started + seconds + paused + unpaid breaks (never truncating paused time)
        I recoveredEnd = cp > started ? cp : (started + secs + paused + unpaidBrk);
        if (recoveredEnd < started) recoveredEnd = started;
        db_.run("UPDATE sessions SET ended=?, status='recovered', updated_at=? WHERE id=?",
                {std::to_string(recoveredEnd), std::to_string(utcSeconds()), std::to_string(id)});
        S summary = "Recovered session #" + std::to_string(id) +
                    " started " + formatDateTimeLocal(started) +
                    ", closed at checkpoint " + formatDateTimeLocal(recoveredEnd) +
                    " (worked " + formatDuration(secs) + ")";
        db_.audit("RECOVER", "session", id, "active", "recovered", summary);
        if (recoveredSummaries) recoveredSummaries->push_back(summary);
        count++;
    }
    return count;
}

I SessionManager::createManualSession(const WorkSession& s) {
    if (s.endedUtc <= s.startedUtc) {
        throw std::runtime_error("End time must be after start time");
    }
    if (hasOverlap(s.employeeId, s.startedUtc, s.endedUtc, 0)) {
        throw std::runtime_error("This time entry overlaps an existing session for this employee");
    }
    I totalSpan = s.endedUtc - s.startedUtc;
    I brkUnpaid = std::max<I>(0, s.unpaidBreakSeconds);
    I brkPaid = std::max<I>(0, s.paidBreakSeconds);
    I paused = std::max<I>(0, s.pausedSeconds);
    I worked = s.seconds > 0 ? s.seconds : std::max<I>(0, totalSpan - brkUnpaid - paused);
    I paid = s.billable ? (s.paidSeconds > 0 ? s.paidSeconds : worked) : 0;
    I now = utcSeconds();

    S sql = "INSERT INTO sessions(employee_id,project_id,task_id,started,ended,checkpoint_utc,"
            "seconds,paid,breaks,paid_breaks,unpaid_breaks,paused_sec,idle_sec,"
            "elapsed_ms,paid_ms,break_ms,billable,rate,currency,notes,description,tags,"
            "status,approval_status,is_manual,created_at,updated_at) VALUES(";
    std::vector<S> args;
    auto pushFk = [&](I id) {
        if (id > 0) { sql += "?,"; args.push_back(std::to_string(id)); }
        else { sql += "NULL,"; }
    };
    pushFk(s.employeeId);
    pushFk(s.projectId);
    pushFk(s.taskId);
    sql += "?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
    args.push_back(std::to_string(s.startedUtc));
    args.push_back(std::to_string(s.endedUtc));
    args.push_back(std::to_string(s.endedUtc));
    args.push_back(std::to_string(worked));
    args.push_back(std::to_string(paid));
    args.push_back(std::to_string(brkPaid + brkUnpaid));
    args.push_back(std::to_string(brkPaid));
    args.push_back(std::to_string(brkUnpaid));
    args.push_back(std::to_string(paused));
    args.push_back(std::to_string(std::max<I>(0, s.idleSeconds)));
    args.push_back(std::to_string(worked * 1000));
    args.push_back(std::to_string(paid * 1000));
    args.push_back(std::to_string((brkPaid + brkUnpaid) * 1000));
    args.push_back(s.billable ? "1" : "0");
    args.push_back(std::to_string(std::max<I>(0, s.rateMinor)));
    args.push_back(s.currency.empty() ? "USD" : toUpper(s.currency));
    args.push_back(s.notes);
    args.push_back(s.description);
    args.push_back(s.tags);
    args.push_back("stopped");
    args.push_back(s.approvalStatus.empty() ? "draft" : s.approvalStatus);
    args.push_back("1");
    args.push_back(std::to_string(now));
    args.push_back(std::to_string(now));
    db_.run(sql, args);
    I id = db_.lastInsertId();
    db_.audit("MANUAL_CREATE", "session", id, "",
              formatDateTimeUtc(s.startedUtc) + " - " + formatDateTimeUtc(s.endedUtc));
    return id;
}

void SessionManager::updateSession(const WorkSession& s) {
    if (s.id <= 0) throw std::runtime_error("Invalid session ID");
    WorkSession old = getById(s.id);
    if (s.endedUtc > 0 && s.endedUtc <= s.startedUtc) {
        throw std::runtime_error("End time must be after start time");
    }
    if (s.endedUtc > 0 && hasOverlap(s.employeeId, s.startedUtc, s.endedUtc, s.id)) {
        throw std::runtime_error("Updated time range overlaps another session");
    }
    I worked = std::max<I>(0, s.seconds);
    I paid = s.billable ? std::max<I>(0, s.paidSeconds) : 0;
    db_.run(
        "UPDATE sessions SET started=?,ended=?,checkpoint_utc=?,seconds=?,paid=?,breaks=?,"
        "paid_breaks=?,unpaid_breaks=?,paused_sec=?,idle_sec=?,elapsed_ms=?,paid_ms=?,"
        "break_ms=?,billable=?,rate=?,currency=?,notes=?,description=?,tags=?,updated_at=? WHERE id=?",
        {std::to_string(s.startedUtc), std::to_string(s.endedUtc), std::to_string(s.endedUtc),
         std::to_string(worked), std::to_string(paid),
         std::to_string(s.paidBreakSeconds + s.unpaidBreakSeconds),
         std::to_string(s.paidBreakSeconds), std::to_string(s.unpaidBreakSeconds),
         std::to_string(s.pausedSeconds), std::to_string(s.idleSeconds),
         std::to_string(worked * 1000), std::to_string(paid * 1000),
         std::to_string((s.paidBreakSeconds + s.unpaidBreakSeconds) * 1000),
         s.billable ? "1" : "0", std::to_string(s.rateMinor),
         s.currency.empty() ? "USD" : toUpper(s.currency),
         s.notes, s.description, s.tags, std::to_string(utcSeconds()),
         std::to_string(s.id)});
    db_.audit("UPDATE", "session", s.id,
              "sec=" + std::to_string(old.seconds) + ",billable=" + std::to_string(old.billable) + ",notes=" + old.notes,
              "sec=" + std::to_string(worked) + ",billable=" + std::to_string(s.billable) + ",notes=" + s.notes);
}

void SessionManager::deleteSession(I sessionId) {
    WorkSession old = getById(sessionId);
    if (old.endedUtc == 0) {
        throw std::runtime_error("Cannot delete an active running session. Stop it first.");
    }
    db_.run("DELETE FROM sessions WHERE id=?", {std::to_string(sessionId)});
    db_.audit("DELETE", "session", sessionId,
              "started=" + std::to_string(old.startedUtc) + ",sec=" + std::to_string(old.seconds), "");
}

void SessionManager::setApprovalStatus(I sessionId, const S& status, const S& note) {
    if (status != "draft" && status != "submitted" && status != "approved" && status != "rejected") {
        throw std::runtime_error("Invalid approval status");
    }
    WorkSession old = getById(sessionId);
    db_.run("UPDATE sessions SET approval_status=?, updated_at=? WHERE id=?",
            {status, std::to_string(utcSeconds()), std::to_string(sessionId)});
    db_.audit("APPROVAL", "session", sessionId, old.approvalStatus, status, note);
}

std::pair<I, I> SessionManager::splitSession(I sessionId, I splitAtUtc) {
    WorkSession s = getById(sessionId);
    if (s.endedUtc <= s.startedUtc) throw std::runtime_error("Only completed sessions can be split");
    if (splitAtUtc <= s.startedUtc || splitAtUtc >= s.endedUtc) {
        throw std::runtime_error("Split timestamp must lie strictly between session start and end");
    }
    I span = s.endedUtc - s.startedUtc;
    I leftSpan = splitAtUtc - s.startedUtc;
    I leftSec = (s.seconds * leftSpan) / span;
    I rightSec = s.seconds - leftSec;
    I leftPaid = (s.paidSeconds * leftSpan) / span;
    I rightPaid = s.paidSeconds - leftPaid;

    db_.beginImmediate();
    try {
        db_.run("DELETE FROM sessions WHERE id=?", {std::to_string(sessionId)});
        WorkSession a = s;
        a.endedUtc = splitAtUtc;
        a.seconds = leftSec;
        a.paidSeconds = leftPaid;
        a.unpaidBreakSeconds = (s.unpaidBreakSeconds * leftSpan) / span;
        a.paidBreakSeconds = (s.paidBreakSeconds * leftSpan) / span;
        a.notes = s.notes + " [split 1/2]";
        I id1 = createManualSession(a);

        WorkSession b = s;
        b.startedUtc = splitAtUtc;
        b.seconds = rightSec;
        b.paidSeconds = rightPaid;
        b.unpaidBreakSeconds = s.unpaidBreakSeconds - a.unpaidBreakSeconds;
        b.paidBreakSeconds = s.paidBreakSeconds - a.paidBreakSeconds;
        b.notes = s.notes + " [split 2/2]";
        I id2 = createManualSession(b);

        db_.audit("SPLIT", "session", sessionId,
                  "orig=" + std::to_string(sessionId),
                  "parts=" + std::to_string(id1) + "," + std::to_string(id2));
        db_.commit();
        return {id1, id2};
    } catch (...) {
        db_.rollback();
        throw;
    }
}

I SessionManager::mergeSessions(I firstSessionId, I secondSessionId) {
    if (firstSessionId == secondSessionId) throw std::runtime_error("Cannot merge a session with itself");
    WorkSession a = getById(firstSessionId);
    WorkSession b = getById(secondSessionId);
    if (a.endedUtc == 0 || b.endedUtc == 0) {
        throw std::runtime_error("Only completed sessions can be merged");
    }
    if (a.employeeId != b.employeeId) {
        throw std::runtime_error("Sessions must belong to the same employee to merge");
    }
    if (a.startedUtc > b.startedUtc) std::swap(a, b);
    WorkSession merged = a;
    merged.endedUtc = std::max(a.endedUtc, b.endedUtc);
    merged.seconds = a.seconds + b.seconds;
    merged.paidSeconds = a.paidSeconds + b.paidSeconds;
    merged.paidBreakSeconds = a.paidBreakSeconds + b.paidBreakSeconds;
    merged.unpaidBreakSeconds = a.unpaidBreakSeconds + b.unpaidBreakSeconds;
    merged.pausedSeconds = a.pausedSeconds + b.pausedSeconds;
    merged.idleSeconds = a.idleSeconds + b.idleSeconds;
    merged.notes = a.notes + (a.notes.empty() || b.notes.empty() ? "" : " | ") + b.notes;

    db_.beginImmediate();
    try {
        db_.run("DELETE FROM sessions WHERE id=? OR id=?",
                {std::to_string(firstSessionId), std::to_string(secondSessionId)});
        I newId = createManualSession(merged);
        db_.audit("MERGE", "session", newId,
                  std::to_string(firstSessionId) + "+" + std::to_string(secondSessionId),
                  std::to_string(newId));
        db_.commit();
        return newId;
    } catch (...) {
        db_.rollback();
        throw;
    }
}

WorkSession SessionManager::getById(I sessionId) {
    auto rows = db_.query(S(SESS_SELECT) + "WHERE s.id=?", {std::to_string(sessionId)});
    if (rows.empty()) throw std::runtime_error("Session not found");
    return sessionFromRow(rows[0]);
}

std::vector<WorkSession> SessionManager::list(const SessionFilter& f) {
    S sql = S(SESS_SELECT) + "WHERE 1=1";
    std::vector<S> args;
    if (f.startUtc > 0) {
        sql += " AND (s.ended IS NULL OR s.ended >= ?)";
        args.push_back(std::to_string(f.startUtc));
    }
    if (f.endUtc > 0) {
        sql += " AND s.started <= ?";
        args.push_back(std::to_string(f.endUtc));
    }
    if (f.employeeId > 0) {
        sql += " AND s.employee_id=?";
        args.push_back(std::to_string(f.employeeId));
    }
    if (f.clientId > 0) {
        sql += " AND p.client_id=?";
        args.push_back(std::to_string(f.clientId));
    }
    if (f.projectId > 0) {
        sql += " AND s.project_id=?";
        args.push_back(std::to_string(f.projectId));
    }
    if (f.taskId > 0) {
        sql += " AND s.task_id=?";
        args.push_back(std::to_string(f.taskId));
    }
    if (f.billableFilter >= 0) {
        sql += " AND s.billable=?";
        args.push_back(f.billableFilter ? "1" : "0");
    }
    if (!trim(f.approvalStatus).empty()) {
        sql += " AND s.approval_status=?";
        args.push_back(f.approvalStatus);
    }
    if (!trim(f.search).empty()) {
        S pat = "%" + trim(f.search) + "%";
        sql += " AND (s.notes LIKE ? OR s.description LIKE ? OR s.tags LIKE ? OR p.name LIKE ? OR t.name LIKE ?)";
        for (int i = 0; i < 5; ++i) args.push_back(pat);
    }
    sql += " ORDER BY s.started DESC LIMIT ?";
    args.push_back(std::to_string(std::max(1, f.limit)));

    std::vector<WorkSession> out;
    for (const auto& r : db_.query(sql, args)) out.push_back(sessionFromRow(r));
    return out;
}

std::vector<CalendarDayAllocation> SessionManager::allocateByLocalDay(I startUtc, I endUtc, I employeeId) {
    SessionFilter f;
    f.startUtc = startUtc;
    f.endUtc = endUtc;
    f.employeeId = employeeId;
    f.limit = 10000;
    auto sessions = list(f);

    std::map<S, CalendarDayAllocation> byDay;
    for (const auto& s : sessions) {
        I sEnd = s.endedUtc > 0 ? s.endedUtc : utcSeconds();
        I clipStart = std::max(s.startedUtc, startUtc);
        I clipEnd = std::min(sEnd, endUtc);
        if (clipEnd <= clipStart) continue;
        I totalSpan = std::max<I>(1, sEnd - s.startedUtc);

        // Slice across local midnight boundaries accurately
        I cursor = clipStart;
        while (cursor < clipEnd) {
            std::tm tmDay = toLocalTm(cursor);
            tmDay.tm_hour = 23; tmDay.tm_min = 59; tmDay.tm_sec = 59;
            I dayEnd = fromLocalTm(tmDay) + 1;
            if (dayEnd <= cursor) dayEnd = cursor + 86400; // DST safety guard
            I sliceEnd = std::min(clipEnd, dayEnd);
            I sliceSpan = sliceEnd - cursor;

            S ymd = formatDateLocal(cursor);
            auto& d = byDay[ymd];
            d.date = ymd;
            d.totalSeconds += (s.seconds * sliceSpan) / totalSpan;
            if (s.billable) {
                d.billableSeconds += (s.paidSeconds * sliceSpan) / totalSpan;
            }
            d.breakSeconds += (s.breakSeconds * sliceSpan) / totalSpan;
            d.paidBreakSeconds += (s.paidBreakSeconds * sliceSpan) / totalSpan;
            d.unpaidBreakSeconds += (s.unpaidBreakSeconds * sliceSpan) / totalSpan;
            d.idleSeconds += (s.idleSeconds * sliceSpan) / totalSpan;

            cursor = sliceEnd;
        }
    }

    std::vector<CalendarDayAllocation> out;
    for (const auto& kv : byDay) out.push_back(kv.second);
    return out;
}

CalendarDayAllocation SessionManager::totalsForRange(I startUtc, I endUtc, I employeeId) {
    CalendarDayAllocation tot;
    for (const auto& d : allocateByLocalDay(startUtc, endUtc, employeeId)) {
        tot.totalSeconds += d.totalSeconds;
        tot.billableSeconds += d.billableSeconds;
        tot.breakSeconds += d.breakSeconds;
        tot.paidBreakSeconds += d.paidBreakSeconds;
        tot.unpaidBreakSeconds += d.unpaidBreakSeconds;
        tot.idleSeconds += d.idleSeconds;
    }
    return tot;
}

I SessionManager::saveTemplate(const SessionTemplate& t) {
    if (trim(t.name).empty()) throw std::runtime_error("Template name is required");
    if (t.id > 0) {
        db_.run("UPDATE session_templates SET name=?,employee_id=?,project_id=?,task_id=?,"
                "billable=?,notes=?,tags=? WHERE id=?",
                {trim(t.name), nullableFk(t.employeeId), nullableFk(t.projectId),
                 nullableFk(t.taskId), t.billable ? "1" : "0", t.notes, t.tags,
                 std::to_string(t.id)});
        return t.id;
    }
    S sql = "INSERT INTO session_templates(name,employee_id,project_id,task_id,billable,notes,tags) VALUES(?,";
    std::vector<S> args = {trim(t.name)};
    auto pushFk = [&](I id) {
        if (id > 0) { sql += "?,"; args.push_back(std::to_string(id)); }
        else { sql += "NULL,"; }
    };
    pushFk(t.employeeId); pushFk(t.projectId); pushFk(t.taskId);
    sql += "?,?,?)";
    args.push_back(t.billable ? "1" : "0");
    args.push_back(t.notes);
    args.push_back(t.tags);
    db_.run(sql, args);
    return db_.lastInsertId();
}

void SessionManager::deleteTemplate(I id) {
    db_.run("DELETE FROM session_templates WHERE id=?", {std::to_string(id)});
}

std::vector<SessionTemplate> SessionManager::listTemplates() {
    auto rows = db_.query("SELECT id,name,COALESCE(employee_id,0),COALESCE(project_id,0),"
                          "COALESCE(task_id,0),billable,notes,tags FROM session_templates ORDER BY name");
    std::vector<SessionTemplate> out;
    for (const auto& r : rows) {
        SessionTemplate t;
        t.id = parseLongSafe(r[0]);
        t.name = r[1];
        t.employeeId = parseLongSafe(r[2]);
        t.projectId = parseLongSafe(r[3]);
        t.taskId = parseLongSafe(r[4]);
        t.billable = parseLongSafe(r[5], 1) != 0;
        t.notes = r[6];
        t.tags = r[7];
        out.push_back(t);
    }
    return out;
}

static std::vector<S> parseCsvLine(const S& line) {
    std::vector<S> cols;
    S cur;
    bool inQuotes = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (inQuotes) {
            if (c == '\"') {
                if (i + 1 < line.size() && line[i + 1] == '\"') { cur += '\"'; ++i; }
                else inQuotes = false;
            } else {
                cur += c;
            }
        } else {
            if (c == '\"') inQuotes = true;
            else if (c == ',') { cols.push_back(cur); cur.clear(); }
            else if (c != '\r') cur += c;
        }
    }
    cols.push_back(cur);
    return cols;
}

std::vector<SessionManager::CsvImportRow> SessionManager::previewCsvImport(const S& filePath) {
    std::ifstream f(filePath, std::ios::binary);
    if (!f) throw std::runtime_error("Cannot open CSV file for import");
    std::vector<CsvImportRow> rows;
    S line;
    bool first = true;
    while (std::getline(f, line)) {
        if (first) {
            first = false;
            // Strip UTF-8 BOM if present
            if (line.size() >= 3 && (unsigned char)line[0] == 0xEF &&
                (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) {
                line = line.substr(3);
            }
            if (toLower(line).find("start") != S::npos) continue; // skip header
        }
        if (trim(line).empty()) continue;
        auto cols = parseCsvLine(line);
        CsvImportRow r;
        if (cols.size() < 2) {
            r.error = "Need at least started_utc and ended_utc columns";
            rows.push_back(r);
            continue;
        }
        r.startedUtc = trim(cols[0]);
        r.endedUtc = trim(cols[1]);
        if (cols.size() > 2) r.employee = trim(cols[2]);
        if (cols.size() > 3) r.project = trim(cols[3]);
        if (cols.size() > 4) r.task = trim(cols[4]);
        if (cols.size() > 5) r.notes = trim(cols[5]);
        if (cols.size() > 6) {
            S b = toLower(trim(cols[6]));
            r.billable = (b != "0" && b != "false" && b != "no");
        }
        I sUtc = parseLongSafe(r.startedUtc, -1);
        I eUtc = parseLongSafe(r.endedUtc, -1);
        if (sUtc <= 0 || eUtc <= sUtc) {
            r.valid = false;
            r.error = "Invalid epoch timestamps (end must be > start)";
        } else {
            r.valid = true;
            if (hasOverlap(0, sUtc, eUtc, 0)) {
                r.duplicate = true;
                r.error = "Overlaps existing session";
            }
        }
        rows.push_back(r);
    }
    return rows;
}

int SessionManager::commitCsvImport(const std::vector<CsvImportRow>& rows, I defaultEmployeeId) {
    int imported = 0;
    for (const auto& r : rows) {
        if (!r.valid || r.duplicate) continue;
        I sUtc = parseLongSafe(r.startedUtc);
        I eUtc = parseLongSafe(r.endedUtc);
        WorkSession ws;
        ws.employeeId = defaultEmployeeId;
        ws.startedUtc = sUtc;
        ws.endedUtc = eUtc;
        ws.seconds = eUtc - sUtc;
        ws.paidSeconds = r.billable ? ws.seconds : 0;
        ws.billable = r.billable;
        ws.notes = r.notes;
        ws.isManual = true;
        try {
            createManualSession(ws);
            imported++;
        } catch (...) {
            // Skip conflicting row safely
        }
    }
    return imported;
}

std::vector<std::vector<S>> SessionManager::listAuditLog(int limit) {
    return db_.query(
        "SELECT id, datetime(stamp,'unixepoch','localtime'), COALESCE(action,''), "
        "COALESCE(entity_type,''), COALESCE(entity_id,0), COALESCE(old_value,''), "
        "COALESCE(new_value,''), COALESCE(detail,'') FROM audit ORDER BY id DESC LIMIT ?",
        {std::to_string(std::max(1, limit))});
}

} // namespace geo
