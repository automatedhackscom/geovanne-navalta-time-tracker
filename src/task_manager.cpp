#include "managers.hpp"

namespace geo {

static Task taskFromRow(const std::vector<S>& r) {
    Task t;
    t.id = parseLongSafe(r[0]);
    t.projectId = parseLongSafe(r[1]);
    t.projectName = r[2];
    t.name = r[3];
    t.description = r[4];
    t.priority = r[5].empty() ? "medium" : r[5];
    t.deadline = r[6];
    t.estimatedSeconds = parseLongSafe(r[7]);
    t.actualSeconds = parseLongSafe(r[8]);
    t.completed = parseLongSafe(r[9]) != 0;
    t.favorite = parseLongSafe(r[10]) != 0;
    t.tags = r[11];
    t.archived = parseLongSafe(r[12]) != 0;
    t.createdAt = parseLongSafe(r[13]);
    t.updatedAt = parseLongSafe(r[14]);
    return t;
}

static const char* TASK_SELECT =
    "SELECT t.id,COALESCE(t.project_id,0),COALESCE(p.name,''),t.name,t.description,"
    "t.priority,t.deadline,t.estimated_sec,"
    "COALESCE((SELECT SUM(s.seconds) FROM sessions s WHERE s.task_id=t.id),0),"
    "t.completed,t.favorite,t.tags,t.archived,t.created_at,t.updated_at "
    "FROM tasks t LEFT JOIN projects p ON p.id=t.project_id ";

I TaskManager::create(const Task& t) {
    if (trim(t.name).empty()) throw std::runtime_error("Task name is required");
    I now = utcSeconds();
    if (t.projectId > 0) {
        db_.run(
            "INSERT INTO tasks(project_id,name,description,priority,deadline,estimated_sec,"
            "completed,favorite,tags,archived,created_at,updated_at) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)",
            {std::to_string(t.projectId), trim(t.name), t.description, t.priority,
             t.deadline, std::to_string(t.estimatedSeconds),
             t.completed ? "1" : "0", t.favorite ? "1" : "0", t.tags,
             t.archived ? "1" : "0", std::to_string(now), std::to_string(now)});
    } else {
        db_.run(
            "INSERT INTO tasks(project_id,name,description,priority,deadline,estimated_sec,"
            "completed,favorite,tags,archived,created_at,updated_at) VALUES(NULL,?,?,?,?,?,?,?,?,?,?,?)",
            {trim(t.name), t.description, t.priority,
             t.deadline, std::to_string(t.estimatedSeconds),
             t.completed ? "1" : "0", t.favorite ? "1" : "0", t.tags,
             t.archived ? "1" : "0", std::to_string(now), std::to_string(now)});
    }
    I id = db_.lastInsertId();
    db_.audit("CREATE", "task", id, "", t.name);
    return id;
}

void TaskManager::update(const Task& t) {
    if (t.id <= 0) throw std::runtime_error("Invalid task ID");
    if (trim(t.name).empty()) throw std::runtime_error("Task name is required");
    if (t.projectId > 0) {
        db_.run(
            "UPDATE tasks SET project_id=?,name=?,description=?,priority=?,deadline=?,"
            "estimated_sec=?,completed=?,favorite=?,tags=?,updated_at=? WHERE id=?",
            {std::to_string(t.projectId), trim(t.name), t.description, t.priority,
             t.deadline, std::to_string(t.estimatedSeconds),
             t.completed ? "1" : "0", t.favorite ? "1" : "0", t.tags,
             std::to_string(utcSeconds()), std::to_string(t.id)});
    } else {
        db_.run(
            "UPDATE tasks SET project_id=NULL,name=?,description=?,priority=?,deadline=?,"
            "estimated_sec=?,completed=?,favorite=?,tags=?,updated_at=? WHERE id=?",
            {trim(t.name), t.description, t.priority,
             t.deadline, std::to_string(t.estimatedSeconds),
             t.completed ? "1" : "0", t.favorite ? "1" : "0", t.tags,
             std::to_string(utcSeconds()), std::to_string(t.id)});
    }
    db_.audit("UPDATE", "task", t.id, "", t.name);
}

void TaskManager::setArchived(I id, bool archived) {
    db_.run("UPDATE tasks SET archived=?, updated_at=? WHERE id=?",
            {archived ? "1" : "0", std::to_string(utcSeconds()), std::to_string(id)});
    db_.audit(archived ? "ARCHIVE" : "RESTORE", "task", id, "", archived ? "archived" : "active");
}

void TaskManager::setCompleted(I id, bool completed) {
    db_.run("UPDATE tasks SET completed=?, updated_at=? WHERE id=?",
            {completed ? "1" : "0", std::to_string(utcSeconds()), std::to_string(id)});
    db_.audit("UPDATE", "task", id, "", completed ? "completed" : "open");
}

void TaskManager::setFavorite(I id, bool fav) {
    db_.run("UPDATE tasks SET favorite=?, updated_at=? WHERE id=?",
            {fav ? "1" : "0", std::to_string(utcSeconds()), std::to_string(id)});
}

bool TaskManager::remove(I id) {
    auto used = db_.query("SELECT COUNT(*) FROM sessions WHERE task_id=?", {std::to_string(id)});
    if (!used.empty() && parseLongSafe(used[0][0]) > 0) return false;
    db_.run("DELETE FROM tasks WHERE id=?", {std::to_string(id)});
    db_.audit("DELETE", "task", id, "", "");
    return true;
}

Task TaskManager::getById(I id) {
    auto rows = db_.query(S(TASK_SELECT) + "WHERE t.id=?", {std::to_string(id)});
    if (rows.empty()) throw std::runtime_error("Task not found");
    return taskFromRow(rows[0]);
}

std::vector<Task> TaskManager::list(I projectFilter, const S& search,
                                    bool includeArchived, bool favoritesOnly) {
    S sql = S(TASK_SELECT) + "WHERE 1=1";
    std::vector<S> args;
    if (!includeArchived) sql += " AND t.archived=0";
    if (projectFilter > 0) {
        sql += " AND t.project_id=?";
        args.push_back(std::to_string(projectFilter));
    }
    if (favoritesOnly) sql += " AND t.favorite=1";
    if (!trim(search).empty()) {
        S pat = "%" + trim(search) + "%";
        sql += " AND (t.name LIKE ? OR t.description LIKE ? OR t.tags LIKE ?)";
        args.push_back(pat); args.push_back(pat); args.push_back(pat);
    }
    sql += " ORDER BY t.favorite DESC, t.completed ASC, t.name COLLATE NOCASE ASC";
    std::vector<Task> out;
    for (const auto& r : db_.query(sql, args)) out.push_back(taskFromRow(r));
    return out;
}

} // namespace geo
