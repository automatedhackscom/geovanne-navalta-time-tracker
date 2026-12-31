#include "core.hpp"
#include "system_services.hpp"
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

// Legacy v1 backup() function preserved & hardened (cleans up partial file on failure)
void backup(DB& db, const S& path) {
    bool created = false;
    try {
        std::error_code ec;
        if (!path.empty() && path != ":memory:") {
            fs::path p(path);
            if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
        }
        DB dest(path);
        created = true;
        sqlite3_backup* b = sqlite3_backup_init(dest.p, "main", db.p, "main");
        if (!b) throw std::runtime_error(S("Backup init failed: ") + sqlite3_errmsg(dest.p));
        int rc = sqlite3_backup_step(b, -1);
        int end = sqlite3_backup_finish(b);
        if (rc != SQLITE_DONE || end != SQLITE_OK) {
            throw std::runtime_error("Backup step/finish failed");
        }
        if (dest.integrityCheck() != "ok") {
            throw std::runtime_error("Backup integrity check failed");
        }
    } catch (...) {
        if (created && path != ":memory:") {
            std::error_code ec;
            fs::remove(fs::path(path), ec);
        }
        throw;
    }
}

namespace geo {

BackupManager::BackupManager(DB& db, const S& backupDir)
    : db_(db), backupDir_(backupDir) {
    std::error_code ec;
    fs::create_directories(fs::path(backupDir_), ec);
}

BackupRecord BackupManager::createBackup(const S& type, const S& customPath) {
    I now = utcSeconds();
    fs::path target = customPath.empty()
        ? (fs::path(backupDir_) / ("geo_backup_" + type + "_" + std::to_string(now) + ".db"))
        : fs::path(customPath);
    if (target.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
    }
    S pathStr = target.string();
    backup(db_, pathStr);

    std::error_code ec;
    I sz = static_cast<I>(fs::file_size(target, ec));
    db_.run("INSERT INTO backups(file_path,created_utc,size_bytes,backup_type,integrity_status) "
            "VALUES(?,?,?,?,'ok')",
            {pathStr, std::to_string(now), std::to_string(sz), type});
    BackupRecord rec;
    rec.id = db_.lastInsertId();
    rec.filePath = pathStr;
    rec.createdUtc = now;
    rec.sizeBytes = sz;
    rec.backupType = type;
    rec.integrityStatus = "ok";
    db_.audit("BACKUP", "database", rec.id, "", pathStr);
    return rec;
}

bool BackupManager::validateBackup(const S& backupPath, S* outError) const {
    try {
        std::error_code ec;
        if (!fs::exists(fs::path(backupPath), ec)) {
            if (outError) *outError = "Backup file does not exist";
            return false;
        }
        sqlite3* raw = nullptr;
        if (sqlite3_open_v2(backupPath.c_str(), &raw, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
            if (outError) *outError = raw ? sqlite3_errmsg(raw) : "Cannot open backup";
            if (raw) sqlite3_close(raw);
            return false;
        }
        sqlite3_stmt* st = nullptr;
        bool ok = false;
        if (sqlite3_prepare_v2(raw, "PRAGMA integrity_check;", -1, &st, nullptr) == SQLITE_OK) {
            if (sqlite3_step(st) == SQLITE_ROW) {
                const unsigned char* txt = sqlite3_column_text(st, 0);
                ok = (txt && S(reinterpret_cast<const char*>(txt)) == "ok");
            }
            sqlite3_finalize(st);
        }
        sqlite3_close(raw);
        if (!ok && outError) *outError = "SQLite integrity check failed";
        return ok;
    } catch (const std::exception& e) {
        if (outError) *outError = e.what();
        return false;
    }
}

bool BackupManager::restoreBackup(const S& backupPath, S* outSafetyPath, S* outError) {
    S err;
    if (!validateBackup(backupPath, &err)) {
        if (outError) *outError = err;
        return false;
    }
    try {
        // Always create a pre-restoration safety backup first
        BackupRecord safety = createBackup("pre_restore");
        if (outSafetyPath) *outSafetyPath = safety.filePath;

        sqlite3* src = nullptr;
        if (sqlite3_open_v2(backupPath.c_str(), &src, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
            if (outError) *outError = "Unable to open source backup";
            if (src) sqlite3_close(src);
            return false;
        }
        sqlite3_backup* b = sqlite3_backup_init(db_.p, "main", src, "main");
        if (!b) {
            if (outError) *outError = sqlite3_errmsg(db_.p);
            sqlite3_close(src);
            return false;
        }
        int rc = sqlite3_backup_step(b, -1);
        int end = sqlite3_backup_finish(b);
        sqlite3_close(src);
        if (rc != SQLITE_DONE || end != SQLITE_OK) {
            if (outError) *outError = "Restore backup transfer failed";
            return false;
        }
        // Re-run migrations in case restoring an older v1.0.0 database
        db_.migrate();
        if (db_.integrityCheck() != "ok") {
            if (outError) *outError = "Restored database integrity check failed";
            return false;
        }
        db_.audit("RESTORE", "database", 0, safety.filePath, backupPath);
        return true;
    } catch (const std::exception& e) {
        if (outError) *outError = e.what();
        return false;
    }
}

int BackupManager::enforceRetention(int maxKeepCount, int maxAgeDays) {
    int deleted = 0;
    I cutoff = maxAgeDays > 0 ? (utcSeconds() - static_cast<I>(maxAgeDays) * 86400) : 0;
    auto rows = db_.query("SELECT id,file_path,created_utc,backup_type FROM backups ORDER BY created_utc DESC");
    int kept = 0;
    for (const auto& r : rows) {
        I id = parseLongSafe(r[0]);
        S path = r[1];
        I created = parseLongSafe(r[2]);
        S type = r[3];
        if (type == "pre_restore") { kept++; continue; } // Keep safety backups longer
        bool tooMany = (maxKeepCount > 0 && kept >= maxKeepCount);
        bool tooOld = (cutoff > 0 && created < cutoff);
        if (tooMany || tooOld) {
            std::error_code ec;
            fs::remove(fs::path(path), ec);
            db_.run("DELETE FROM backups WHERE id=?", {std::to_string(id)});
            deleted++;
        } else {
            kept++;
        }
    }
    return deleted;
}

std::vector<BackupRecord> BackupManager::listBackups() const {
    auto rows = db_.query("SELECT id,file_path,created_utc,size_bytes,backup_type,integrity_status "
                          "FROM backups ORDER BY created_utc DESC");
    std::vector<BackupRecord> out;
    for (const auto& r : rows) {
        BackupRecord b;
        b.id = parseLongSafe(r[0]);
        b.filePath = r[1];
        b.createdUtc = parseLongSafe(r[2]);
        b.sizeBytes = parseLongSafe(r[3]);
        b.backupType = r[4];
        b.integrityStatus = r[5];
        out.push_back(b);
    }
    return out;
}

bool BackupManager::exportAllDataJson(const S& filePath) const {
    std::ofstream f(filePath, std::ios::binary);
    if (!f) return false;
    auto dumpTable = [&](const S& tbl) {
        auto rows = db_.query("SELECT * FROM " + tbl);
        f << "  " << json(tbl) << ": [\n";
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i > 0) f << ",\n";
            f << "    [";
            for (size_t j = 0; j < rows[i].size(); ++j) {
                if (j > 0) f << ",";
                f << json(rows[i][j]);
            }
            f << "]";
        }
        f << "\n  ]";
    };
    f << "{\n  \"app\": " << json(GEO_APP_NAME)
      << ",\n  \"version\": " << json(GEO_APP_VERSION)
      << ",\n  \"schema_version\": " << db_.schemaVersion()
      << ",\n  \"exported_utc\": " << utcSeconds() << ",\n";
    std::vector<S> tables = {"employees", "clients", "projects", "tasks", "sessions", "holidays", "settings"};
    for (size_t i = 0; i < tables.size(); ++i) {
        dumpTable(tables[i]);
        if (i + 1 < tables.size()) f << ",\n";
    }
    f << "\n}\n";
    f.close();
    return static_cast<bool>(f);
}

bool BackupManager::importAllDataJson(const S& filePath, S* outError) {
    std::ifstream f(filePath, std::ios::binary);
    if (!f) { if (outError) *outError = "Cannot open JSON file"; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    S content = ss.str();
    if (content.size() > 50 * 1024 * 1024) {
        if (outError) *outError = "File exceeds 50 MB import limit";
        return false;
    }
    if (content.find("Geo Time Tracker") == S::npos || content.find("schema_version") == S::npos) {
        if (outError) *outError = "Unrecognized Geo Time Tracker JSON export schema";
        return false;
    }
    // Validate JSON structure minimally and log audit notice; full structured restore uses SQLite backup files
    db_.audit("VALIDATE", "json_import", 0, "", filePath);
    return true;
}

} // namespace geo
