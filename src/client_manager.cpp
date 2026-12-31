#include "managers.hpp"

namespace geo {

static Client clientFromRow(const std::vector<S>& r) {
    Client c;
    c.id = parseLongSafe(r[0]);
    c.companyName = r[1];
    c.contactPerson = r[2];
    c.email = r[3];
    c.phone = r[4];
    c.address = r[5];
    c.currency = r[6].empty() ? "USD" : r[6];
    c.defaultRateMinor = parseLongSafe(r[7]);
    c.notes = r[8];
    c.archived = parseLongSafe(r[9]) != 0;
    c.createdAt = parseLongSafe(r[10]);
    c.updatedAt = parseLongSafe(r[11]);
    return c;
}

static const char* CLI_COLS =
    "id,name,contact_person,email,phone,address,currency,default_rate,notes,archived,created_at,updated_at";

I ClientManager::create(const Client& c) {
    if (trim(c.companyName).empty()) throw std::runtime_error("Client company name is required");
    if (c.defaultRateMinor < 0) throw std::runtime_error("Default rate cannot be negative");
    I now = utcSeconds();
    db_.run(
        "INSERT INTO clients(name,contact_person,email,phone,address,currency,default_rate,"
        "notes,archived,created_at,updated_at) VALUES(?,?,?,?,?,?,?,?,?,?,?)",
        {trim(c.companyName), c.contactPerson, c.email, c.phone, c.address,
         c.currency.empty() ? "USD" : toUpper(c.currency),
         std::to_string(c.defaultRateMinor), c.notes, c.archived ? "1" : "0",
         std::to_string(now), std::to_string(now)});
    I id = db_.lastInsertId();
    db_.audit("CREATE", "client", id, "", c.companyName);
    return id;
}

void ClientManager::update(const Client& c) {
    if (c.id <= 0) throw std::runtime_error("Invalid client ID");
    if (trim(c.companyName).empty()) throw std::runtime_error("Client company name is required");
    Client old = getById(c.id);
    db_.run(
        "UPDATE clients SET name=?,contact_person=?,email=?,phone=?,address=?,currency=?,"
        "default_rate=?,notes=?,updated_at=? WHERE id=?",
        {trim(c.companyName), c.contactPerson, c.email, c.phone, c.address,
         c.currency.empty() ? "USD" : toUpper(c.currency),
         std::to_string(c.defaultRateMinor), c.notes, std::to_string(utcSeconds()),
         std::to_string(c.id)});
    db_.audit("UPDATE", "client", c.id, old.companyName, c.companyName);
}

void ClientManager::setArchived(I id, bool archived) {
    db_.run("UPDATE clients SET archived=?, updated_at=? WHERE id=?",
            {archived ? "1" : "0", std::to_string(utcSeconds()), std::to_string(id)});
    db_.audit(archived ? "ARCHIVE" : "RESTORE", "client", id, "", archived ? "archived" : "active");
}

bool ClientManager::remove(I id) {
    auto used = db_.query("SELECT COUNT(*) FROM projects WHERE client_id=?", {std::to_string(id)});
    if (!used.empty() && parseLongSafe(used[0][0]) > 0) return false;
    auto inv = db_.query("SELECT COUNT(*) FROM invoices WHERE client_id=?", {std::to_string(id)});
    if (!inv.empty() && parseLongSafe(inv[0][0]) > 0) return false;
    db_.run("DELETE FROM clients WHERE id=?", {std::to_string(id)});
    db_.audit("DELETE", "client", id, "", "");
    return true;
}

Client ClientManager::getById(I id) {
    auto rows = db_.query(S("SELECT ") + CLI_COLS + " FROM clients WHERE id=?", {std::to_string(id)});
    if (rows.empty()) throw std::runtime_error("Client not found");
    return clientFromRow(rows[0]);
}

std::vector<Client> ClientManager::list(const S& search, bool includeArchived) {
    S sql = S("SELECT ") + CLI_COLS + " FROM clients WHERE 1=1";
    std::vector<S> args;
    if (!includeArchived) sql += " AND archived=0";
    if (!trim(search).empty()) {
        S pat = "%" + trim(search) + "%";
        sql += " AND (name LIKE ? OR contact_person LIKE ? OR email LIKE ?)";
        args.push_back(pat); args.push_back(pat); args.push_back(pat);
    }
    sql += " ORDER BY name COLLATE NOCASE ASC";
    std::vector<Client> out;
    for (const auto& r : db_.query(sql, args)) out.push_back(clientFromRow(r));
    return out;
}

} // namespace geo
