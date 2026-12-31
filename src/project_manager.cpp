#include "managers.hpp"

namespace geo {

static Project projectFromRow(const std::vector<S>& r) {
    Project p;
    p.id = parseLongSafe(r[0]);
    p.name = r[1];
    p.clientId = parseLongSafe(r[2]);
    p.clientName = r[3];
    p.description = r[4];
    p.billingType = r[5].empty() ? "hourly" : r[5];
    p.hourlyRateMinor = parseLongSafe(r[6]);
    p.fixedPriceMinor = parseLongSafe(r[7]);
    p.currency = r[8].empty() ? "USD" : r[8];
    p.estimatedSeconds = parseLongSafe(r[9]);
    p.deadline = r[10];
    p.status = r[11].empty() ? "active" : r[11];
    p.colorHex = r[12].empty() ? "#2563EB" : r[12];
    p.billable = parseLongSafe(r[13], 1) != 0;
    p.favorite = parseLongSafe(r[14]) != 0;
    p.budgetAlertPercent = parseLongSafe(r[15], 80);
    p.notes = r[16];
    p.archived = parseLongSafe(r[17]) != 0;
    p.createdAt = parseLongSafe(r[18]);
    p.updatedAt = parseLongSafe(r[19]);
    p.trackedSeconds = parseLongSafe(r[20]);
    p.billableSeconds = parseLongSafe(r[21]);
    p.totalTasks = parseLongSafe(r[22]);
    p.completedTasks = parseLongSafe(r[23]);
    return p;
}

static const char* PROJ_SELECT =
    "SELECT p.id,p.name,COALESCE(p.client_id,0),COALESCE(c.name,''),"
    "p.description,p.billing_type,p.hourly_rate,p.fixed_price,p.currency,"
    "p.estimated_sec,p.deadline,p.status,p.color_hex,p.billable,p.favorite,"
    "p.budget_alert_pct,p.notes,p.archived,p.created_at,p.updated_at,"
    "COALESCE((SELECT SUM(s.seconds) FROM sessions s WHERE s.project_id=p.id),0),"
    "COALESCE((SELECT SUM(s.paid) FROM sessions s WHERE s.project_id=p.id AND s.billable=1),0),"
    "(SELECT COUNT(*) FROM tasks t WHERE t.project_id=p.id AND t.archived=0),"
    "(SELECT COUNT(*) FROM tasks t WHERE t.project_id=p.id AND t.archived=0 AND t.completed=1) "
    "FROM projects p LEFT JOIN clients c ON c.id=p.client_id ";

I ProjectManager::create(const Project& p) {
    if (trim(p.name).empty()) throw std::runtime_error("Project name is required");
    I now = utcSeconds();
    S clientVal = p.clientId > 0 ? std::to_string(p.clientId) : "";
    if (p.clientId > 0) {
        db_.run(
            "INSERT INTO projects(name,client_id,description,billing_type,hourly_rate,fixed_price,"
            "currency,estimated_sec,deadline,status,color_hex,billable,favorite,budget_alert_pct,"
            "notes,archived,created_at,updated_at) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
            {trim(p.name), clientVal, p.description, p.billingType,
             std::to_string(p.hourlyRateMinor), std::to_string(p.fixedPriceMinor),
             p.currency.empty() ? "USD" : toUpper(p.currency),
             std::to_string(p.estimatedSeconds), p.deadline, p.status, p.colorHex,
             p.billable ? "1" : "0", p.favorite ? "1" : "0",
             std::to_string(p.budgetAlertPercent), p.notes, p.archived ? "1" : "0",
             std::to_string(now), std::to_string(now)});
    } else {
        db_.run(
            "INSERT INTO projects(name,client_id,description,billing_type,hourly_rate,fixed_price,"
            "currency,estimated_sec,deadline,status,color_hex,billable,favorite,budget_alert_pct,"
            "notes,archived,created_at,updated_at) VALUES(?,NULL,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
            {trim(p.name), p.description, p.billingType,
             std::to_string(p.hourlyRateMinor), std::to_string(p.fixedPriceMinor),
             p.currency.empty() ? "USD" : toUpper(p.currency),
             std::to_string(p.estimatedSeconds), p.deadline, p.status, p.colorHex,
             p.billable ? "1" : "0", p.favorite ? "1" : "0",
             std::to_string(p.budgetAlertPercent), p.notes, p.archived ? "1" : "0",
             std::to_string(now), std::to_string(now)});
    }
    I id = db_.lastInsertId();
    db_.audit("CREATE", "project", id, "", p.name);
    return id;
}

void ProjectManager::update(const Project& p) {
    if (p.id <= 0) throw std::runtime_error("Invalid project ID");
    if (trim(p.name).empty()) throw std::runtime_error("Project name is required");
    Project old = getById(p.id);
    if (p.clientId > 0) {
        db_.run(
            "UPDATE projects SET name=?,client_id=?,description=?,billing_type=?,hourly_rate=?,"
            "fixed_price=?,currency=?,estimated_sec=?,deadline=?,status=?,color_hex=?,billable=?,"
            "favorite=?,budget_alert_pct=?,notes=?,updated_at=? WHERE id=?",
            {trim(p.name), std::to_string(p.clientId), p.description, p.billingType,
             std::to_string(p.hourlyRateMinor), std::to_string(p.fixedPriceMinor),
             p.currency.empty() ? "USD" : toUpper(p.currency),
             std::to_string(p.estimatedSeconds), p.deadline, p.status, p.colorHex,
             p.billable ? "1" : "0", p.favorite ? "1" : "0",
             std::to_string(p.budgetAlertPercent), p.notes,
             std::to_string(utcSeconds()), std::to_string(p.id)});
    } else {
        db_.run(
            "UPDATE projects SET name=?,client_id=NULL,description=?,billing_type=?,hourly_rate=?,"
            "fixed_price=?,currency=?,estimated_sec=?,deadline=?,status=?,color_hex=?,billable=?,"
            "favorite=?,budget_alert_pct=?,notes=?,updated_at=? WHERE id=?",
            {trim(p.name), p.description, p.billingType,
             std::to_string(p.hourlyRateMinor), std::to_string(p.fixedPriceMinor),
             p.currency.empty() ? "USD" : toUpper(p.currency),
             std::to_string(p.estimatedSeconds), p.deadline, p.status, p.colorHex,
             p.billable ? "1" : "0", p.favorite ? "1" : "0",
             std::to_string(p.budgetAlertPercent), p.notes,
             std::to_string(utcSeconds()), std::to_string(p.id)});
    }
    db_.audit("UPDATE", "project", p.id, old.name, p.name);
}

void ProjectManager::setArchived(I id, bool archived) {
    db_.run("UPDATE projects SET archived=?, status=?, updated_at=? WHERE id=?",
            {archived ? "1" : "0", archived ? "archived" : "active",
             std::to_string(utcSeconds()), std::to_string(id)});
    db_.audit(archived ? "ARCHIVE" : "RESTORE", "project", id, "", archived ? "archived" : "active");
}

void ProjectManager::setFavorite(I id, bool fav) {
    db_.run("UPDATE projects SET favorite=?, updated_at=? WHERE id=?",
            {fav ? "1" : "0", std::to_string(utcSeconds()), std::to_string(id)});
}

bool ProjectManager::remove(I id) {
    auto used = db_.query("SELECT COUNT(*) FROM sessions WHERE project_id=?", {std::to_string(id)});
    if (!used.empty() && parseLongSafe(used[0][0]) > 0) return false;
    db_.run("DELETE FROM tasks WHERE project_id=?", {std::to_string(id)});
    db_.run("DELETE FROM projects WHERE id=?", {std::to_string(id)});
    db_.audit("DELETE", "project", id, "", "");
    return true;
}

Project ProjectManager::getById(I id) {
    auto rows = db_.query(S(PROJ_SELECT) + "WHERE p.id=?", {std::to_string(id)});
    if (rows.empty()) throw std::runtime_error("Project not found");
    return projectFromRow(rows[0]);
}

std::vector<Project> ProjectManager::list(const S& search, bool includeArchived,
                                          I clientFilter, bool favoritesOnly) {
    S sql = S(PROJ_SELECT) + "WHERE 1=1";
    std::vector<S> args;
    if (!includeArchived) sql += " AND p.archived=0";
    if (clientFilter > 0) {
        sql += " AND p.client_id=?";
        args.push_back(std::to_string(clientFilter));
    }
    if (favoritesOnly) sql += " AND p.favorite=1";
    if (!trim(search).empty()) {
        S pat = "%" + trim(search) + "%";
        sql += " AND (p.name LIKE ? OR p.description LIKE ? OR c.name LIKE ?)";
        args.push_back(pat); args.push_back(pat); args.push_back(pat);
    }
    sql += " ORDER BY p.favorite DESC, p.name COLLATE NOCASE ASC";
    std::vector<Project> out;
    for (const auto& r : db_.query(sql, args)) out.push_back(projectFromRow(r));
    return out;
}

std::vector<Project> ProjectManager::listRecent(int limit) {
    auto rows = db_.query(
        S(PROJ_SELECT) +
        "WHERE p.archived=0 ORDER BY COALESCE((SELECT MAX(s.started) FROM sessions s WHERE s.project_id=p.id),0) DESC, p.id DESC LIMIT ?",
        {std::to_string(limit)});
    std::vector<Project> out;
    for (const auto& r : rows) out.push_back(projectFromRow(r));
    return out;
}

std::vector<Project> ProjectManager::listUpcomingDeadlines(int daysAhead) {
    I now = utcSeconds();
    S today = formatDateLocal(now);
    S future = formatDateLocal(now + static_cast<I>(daysAhead) * 86400);
    auto rows = db_.query(
        S(PROJ_SELECT) +
        "WHERE p.archived=0 AND p.status='active' AND p.deadline<>'' AND p.deadline>=? AND p.deadline<=? "
        "ORDER BY p.deadline ASC",
        {today, future});
    std::vector<Project> out;
    for (const auto& r : rows) out.push_back(projectFromRow(r));
    return out;
}

std::vector<S> ProjectManager::checkBudgetAlerts() {
    std::vector<S> alerts;
    for (const auto& p : list("", false)) {
        if (p.estimatedSeconds > 0 && p.budgetAlertPercent > 0) {
            I pct = (p.trackedSeconds * 100) / p.estimatedSeconds;
            if (pct >= 100) {
                alerts.push_back("EXCEEDED: Project '" + p.name + "' is at " + std::to_string(pct) +
                                 "% of estimated hours (" + formatDurationHm(p.trackedSeconds) +
                                 " / " + formatDurationHm(p.estimatedSeconds) + ")");
            } else if (pct >= p.budgetAlertPercent) {
                alerts.push_back("WARNING: Project '" + p.name + "' reached " + std::to_string(pct) +
                                 "% of estimated hours (alert threshold " + std::to_string(p.budgetAlertPercent) + "%)");
            }
        }
    }
    return alerts;
}

} // namespace geo
