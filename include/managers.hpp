#pragma once

#include "core.hpp"
#include "models.hpp"

namespace geo {

class EmployeeManager {
public:
    explicit EmployeeManager(DB& db) : db_(db) {}
    I create(const Employee& e);
    void update(const Employee& e);
    void setArchived(I id, bool archived);
    bool remove(I id); // fails safely if referenced by historical sessions
    Employee getById(I id);
    std::vector<Employee> list(const S& search = "", bool includeArchived = false);
    void addCompensationHistory(const CompensationRecord& c);
    std::vector<CompensationRecord> getCompensationHistory(I employeeId);
    CompensationRecord getEffectiveRate(I employeeId, I atUtc);
private:
    DB& db_;
};

class ClientManager {
public:
    explicit ClientManager(DB& db) : db_(db) {}
    I create(const Client& c);
    void update(const Client& c);
    void setArchived(I id, bool archived);
    bool remove(I id);
    Client getById(I id);
    std::vector<Client> list(const S& search = "", bool includeArchived = false);
private:
    DB& db_;
};

class ProjectManager {
public:
    explicit ProjectManager(DB& db) : db_(db) {}
    I create(const Project& p);
    void update(const Project& p);
    void setArchived(I id, bool archived);
    void setFavorite(I id, bool fav);
    bool remove(I id);
    Project getById(I id);
    std::vector<Project> list(const S& search = "", bool includeArchived = false,
                              I clientFilter = 0, bool favoritesOnly = false);
    std::vector<Project> listRecent(int limit = 8);
    std::vector<Project> listUpcomingDeadlines(int daysAhead = 14);
    std::vector<S> checkBudgetAlerts();
private:
    DB& db_;
};

class TaskManager {
public:
    explicit TaskManager(DB& db) : db_(db) {}
    I create(const Task& t);
    void update(const Task& t);
    void setArchived(I id, bool archived);
    void setCompleted(I id, bool completed);
    void setFavorite(I id, bool fav);
    bool remove(I id);
    Task getById(I id);
    std::vector<Task> list(I projectFilter = 0, const S& search = "",
                           bool includeArchived = false, bool favoritesOnly = false);
private:
    DB& db_;
};

struct SessionFilter {
    I startUtc = 0;
    I endUtc = 0;
    I employeeId = 0;
    I clientId = 0;
    I projectId = 0;
    I taskId = 0;
    int billableFilter = -1; // -1 all, 0 non-billable, 1 billable
    S search;
    S approvalStatus;
    int limit = 500;
};

class SessionManager {
public:
    explicit SessionManager(DB& db) : db_(db) {}

    bool hasActiveSession();
    WorkSession getActiveSession();
    bool hasOverlap(I employeeId, I startUtc, I endUtc, I excludeSessionId = 0);
    std::vector<WorkSession> findDuplicates(I employeeId, I windowSeconds = 300);

    I startSession(I employeeId, I projectId, I taskId, bool billable,
                   I rateMinor, const S& currency, const S& notes,
                   const S& tags, const S& description = "");
    void checkpoint(I sessionId, const Timer& timer, I checkpointUtc = 0);
    void stopSession(I sessionId, const Timer& timer, I endedUtc = 0);
    void recordBreak(I sessionId, I startedUtc, I endedUtc, bool paid);
    void recordSegment(I sessionId, const S& state, I startedUtc, I endedUtc, bool billable);

    // Crash recovery: closes orphaned active sessions using last persisted checkpoint
    int recoverOrphanedSessions(std::vector<S>* recoveredSummaries = nullptr);

    // Historical CRUD + validation + audit trail
    I createManualSession(const WorkSession& s);
    void updateSession(const WorkSession& s);
    void deleteSession(I sessionId);
    void setApprovalStatus(I sessionId, const S& status, const S& note = "");

    // Advanced: Split & Merge with full audit history
    std::pair<I, I> splitSession(I sessionId, I splitAtUtc);
    I mergeSessions(I firstSessionId, I secondSessionId);

    // Queries & calendar-boundary allocation
    WorkSession getById(I sessionId);
    std::vector<WorkSession> list(const SessionFilter& filter);
    std::vector<CalendarDayAllocation> allocateByLocalDay(I startUtc, I endUtc, I employeeId = 0);
    CalendarDayAllocation totalsForRange(I startUtc, I endUtc, I employeeId = 0);

    // Work Session Templates
    I saveTemplate(const SessionTemplate& t);
    void deleteTemplate(I id);
    std::vector<SessionTemplate> listTemplates();

    // CSV Timesheet Import with validation & duplicate detection
    struct CsvImportRow {
        S startedUtc;
        S endedUtc;
        S employee;
        S project;
        S task;
        S notes;
        bool billable = true;
        bool valid = false;
        bool duplicate = false;
        S error;
    };
    std::vector<CsvImportRow> previewCsvImport(const S& filePath);
    int commitCsvImport(const std::vector<CsvImportRow>& rows, I defaultEmployeeId = 0);

    // Audit history
    std::vector<std::vector<S>> listAuditLog(int limit = 200);

private:
    DB& db_;
};

} // namespace geo
