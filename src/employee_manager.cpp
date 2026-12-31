#include "managers.hpp"

namespace geo {

static Employee employeeFromRow(const std::vector<S>& r) {
    Employee e;
    e.id = parseLongSafe(r[0]);
    e.fullName = r[1];
    e.email = r[2];
    e.rateMinor = parseLongSafe(r[3]);
    e.currency = r[4].empty() ? "USD" : r[4];
    e.employeeCode = r[5];
    e.jobTitle = r[6];
    e.company = r[7];
    e.employmentType = r[8];
    e.profileImagePath = r[9];
    e.salaryType = r[10].empty() ? "hourly" : r[10];
    e.overtimeMultiplier = parseDoubleSafe(r[11], 1.5);
    e.employeeTimezone = r[12].empty() ? "Asia/Manila" : r[12];
    e.employerTimezone = r[13].empty() ? "UTC" : r[13];
    e.dailyTargetSeconds = parseLongSafe(r[14], 28800);
    e.weeklyTargetSeconds = parseLongSafe(r[15], 144000);
    e.scheduleSummary = r[16];
    e.notes = r[17];
    e.archived = parseLongSafe(r[18]) != 0;
    e.createdAt = parseLongSafe(r[19]);
    e.updatedAt = parseLongSafe(r[20]);
    return e;
}

static const char* EMP_COLS =
    "id,name,email,rate,currency,employee_code,job_title,company,employment_type,"
    "profile_image,salary_type,overtime_multiplier,employee_tz,employer_tz,"
    "daily_target_sec,weekly_target_sec,schedule_summary,notes,archived,created_at,updated_at";

I EmployeeManager::create(const Employee& e) {
    if (trim(e.fullName).empty()) throw std::runtime_error("Employee full name is required");
    if (e.rateMinor < 0) throw std::runtime_error("Compensation rate cannot be negative");
    I now = utcSeconds();
    db_.run(
        "INSERT INTO employees(name,email,rate,currency,employee_code,job_title,company,"
        "employment_type,profile_image,salary_type,overtime_multiplier,employee_tz,employer_tz,"
        "daily_target_sec,weekly_target_sec,schedule_summary,notes,archived,created_at,updated_at) "
        "VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
        {trim(e.fullName), trim(e.email), std::to_string(e.rateMinor),
         e.currency.empty() ? "USD" : toUpper(e.currency),
         e.employeeCode, e.jobTitle, e.company, e.employmentType, e.profileImagePath,
         e.salaryType.empty() ? "hourly" : e.salaryType,
         std::to_string(e.overtimeMultiplier),
         e.employeeTimezone, e.employerTimezone,
         std::to_string(e.dailyTargetSeconds), std::to_string(e.weeklyTargetSeconds),
         e.scheduleSummary, e.notes, e.archived ? "1" : "0",
         std::to_string(now), std::to_string(now)});
    I id = db_.lastInsertId();
    // Record initial compensation history so future rate changes never alter historical earnings
    CompensationRecord c;
    c.employeeId = id;
    c.salaryType = e.salaryType.empty() ? "hourly" : e.salaryType;
    c.rateMinor = e.rateMinor;
    c.currency = e.currency.empty() ? "USD" : toUpper(e.currency);
    c.overtimeMultiplier = e.overtimeMultiplier;
    c.effectiveFromUtc = now;
    c.notes = "Initial compensation rate";
    addCompensationHistory(c);
    db_.audit("CREATE", "employee", id, "", e.fullName, "Created employee profile");
    return id;
}

void EmployeeManager::update(const Employee& e) {
    if (e.id <= 0) throw std::runtime_error("Invalid employee ID");
    if (trim(e.fullName).empty()) throw std::runtime_error("Employee full name is required");
    if (e.rateMinor < 0) throw std::runtime_error("Compensation rate cannot be negative");
    Employee old = getById(e.id);
    I now = utcSeconds();
    db_.run(
        "UPDATE employees SET name=?,email=?,rate=?,currency=?,employee_code=?,job_title=?,"
        "company=?,employment_type=?,profile_image=?,salary_type=?,overtime_multiplier=?,"
        "employee_tz=?,employer_tz=?,daily_target_sec=?,weekly_target_sec=?,"
        "schedule_summary=?,notes=?,updated_at=? WHERE id=?",
        {trim(e.fullName), trim(e.email), std::to_string(e.rateMinor),
         e.currency.empty() ? "USD" : toUpper(e.currency),
         e.employeeCode, e.jobTitle, e.company, e.employmentType, e.profileImagePath,
         e.salaryType.empty() ? "hourly" : e.salaryType,
         std::to_string(e.overtimeMultiplier),
         e.employeeTimezone, e.employerTimezone,
         std::to_string(e.dailyTargetSeconds), std::to_string(e.weeklyTargetSeconds),
         e.scheduleSummary, e.notes, std::to_string(now), std::to_string(e.id)});
    if (old.rateMinor != e.rateMinor || old.currency != e.currency ||
        old.salaryType != e.salaryType || old.overtimeMultiplier != e.overtimeMultiplier) {
        CompensationRecord c;
        c.employeeId = e.id;
        c.salaryType = e.salaryType.empty() ? "hourly" : e.salaryType;
        c.rateMinor = e.rateMinor;
        c.currency = e.currency.empty() ? "USD" : toUpper(e.currency);
        c.overtimeMultiplier = e.overtimeMultiplier;
        c.effectiveFromUtc = now;
        c.notes = "Updated compensation rate";
        addCompensationHistory(c);
    }
    db_.audit("UPDATE", "employee", e.id, old.fullName + " (" + std::to_string(old.rateMinor) + ")",
              e.fullName + " (" + std::to_string(e.rateMinor) + ")");
}

void EmployeeManager::setArchived(I id, bool archived) {
    db_.run("UPDATE employees SET archived=?, updated_at=? WHERE id=?",
            {archived ? "1" : "0", std::to_string(utcSeconds()), std::to_string(id)});
    db_.audit(archived ? "ARCHIVE" : "RESTORE", "employee", id, "", archived ? "archived" : "active");
}

bool EmployeeManager::remove(I id) {
    auto used = db_.query("SELECT COUNT(*) FROM sessions WHERE employee_id=?", {std::to_string(id)});
    if (!used.empty() && parseLongSafe(used[0][0]) > 0) {
        // Protect historical records from deletion
        return false;
    }
    db_.run("DELETE FROM employees WHERE id=?", {std::to_string(id)});
    db_.audit("DELETE", "employee", id, "", "", "Deleted unreferenced employee");
    return true;
}

Employee EmployeeManager::getById(I id) {
    auto rows = db_.query(S("SELECT ") + EMP_COLS + " FROM employees WHERE id=?", {std::to_string(id)});
    if (rows.empty()) throw std::runtime_error("Employee not found");
    return employeeFromRow(rows[0]);
}

std::vector<Employee> EmployeeManager::list(const S& search, bool includeArchived) {
    S sql = S("SELECT ") + EMP_COLS + " FROM employees WHERE 1=1";
    std::vector<S> args;
    if (!includeArchived) sql += " AND archived=0";
    if (!trim(search).empty()) {
        S pat = "%" + trim(search) + "%";
        sql += " AND (name LIKE ? OR email LIKE ? OR employee_code LIKE ? OR job_title LIKE ?)";
        args.push_back(pat); args.push_back(pat); args.push_back(pat); args.push_back(pat);
    }
    sql += " ORDER BY name COLLATE NOCASE ASC";
    std::vector<Employee> out;
    for (const auto& r : db_.query(sql, args)) out.push_back(employeeFromRow(r));
    return out;
}

void EmployeeManager::addCompensationHistory(const CompensationRecord& c) {
    db_.run("INSERT INTO compensation_history(employee_id,salary_type,rate_minor,currency,"
            "overtime_multiplier,effective_from_utc,notes) VALUES(?,?,?,?,?,?,?)",
            {std::to_string(c.employeeId), c.salaryType, std::to_string(c.rateMinor),
             toUpper(c.currency), std::to_string(c.overtimeMultiplier),
             std::to_string(c.effectiveFromUtc), c.notes});
}

std::vector<CompensationRecord> EmployeeManager::getCompensationHistory(I employeeId) {
    auto rows = db_.query(
        "SELECT id,employee_id,salary_type,rate_minor,currency,overtime_multiplier,"
        "effective_from_utc,notes FROM compensation_history WHERE employee_id=? "
        "ORDER BY effective_from_utc DESC, id DESC",
        {std::to_string(employeeId)});
    std::vector<CompensationRecord> out;
    for (const auto& r : rows) {
        CompensationRecord c;
        c.id = parseLongSafe(r[0]);
        c.employeeId = parseLongSafe(r[1]);
        c.salaryType = r[2];
        c.rateMinor = parseLongSafe(r[3]);
        c.currency = r[4];
        c.overtimeMultiplier = parseDoubleSafe(r[5], 1.5);
        c.effectiveFromUtc = parseLongSafe(r[6]);
        c.notes = r[7];
        out.push_back(c);
    }
    return out;
}

CompensationRecord EmployeeManager::getEffectiveRate(I employeeId, I atUtc) {
    auto rows = db_.query(
        "SELECT id,employee_id,salary_type,rate_minor,currency,overtime_multiplier,"
        "effective_from_utc,notes FROM compensation_history "
        "WHERE employee_id=? AND effective_from_utc<=? "
        "ORDER BY effective_from_utc DESC, id DESC LIMIT 1",
        {std::to_string(employeeId), std::to_string(atUtc)});
    if (!rows.empty()) {
        CompensationRecord c;
        c.id = parseLongSafe(rows[0][0]);
        c.employeeId = parseLongSafe(rows[0][1]);
        c.salaryType = rows[0][2];
        c.rateMinor = parseLongSafe(rows[0][3]);
        c.currency = rows[0][4];
        c.overtimeMultiplier = parseDoubleSafe(rows[0][5], 1.5);
        c.effectiveFromUtc = parseLongSafe(rows[0][6]);
        c.notes = rows[0][7];
        return c;
    }
    Employee e = getById(employeeId);
    CompensationRecord c;
    c.employeeId = e.id;
    c.salaryType = e.salaryType;
    c.rateMinor = e.rateMinor;
    c.currency = e.currency;
    c.overtimeMultiplier = e.overtimeMultiplier;
    c.effectiveFromUtc = 0;
    return c;
}

} // namespace geo
