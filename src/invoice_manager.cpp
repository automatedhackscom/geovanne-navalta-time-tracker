#include "finance.hpp"
#include <cstdio>

namespace geo {

S InvoiceManager::generateNextInvoiceNumber(const S& prefix) {
    auto r = db_.query("SELECT COUNT(*)+1 FROM invoices");
    I next = r.empty() ? 1 : parseLongSafe(r[0][0], 1);
    std::tm lt = toLocalTm(utcSeconds());
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s%04d-%04lld",
                  prefix.empty() ? "INV-" : prefix.c_str(),
                  lt.tm_year + 1900, next);
    S candidate = buf;
    // Guarantee uniqueness even after deletions
    while (!db_.query("SELECT 1 FROM invoices WHERE invoice_number=? LIMIT 1", {candidate}).empty()) {
        next++;
        std::snprintf(buf, sizeof(buf), "%s%04d-%04lld",
                      prefix.empty() ? "INV-" : prefix.c_str(),
                      lt.tm_year + 1900, next);
        candidate = buf;
    }
    return candidate;
}

I InvoiceManager::createFromSessions(I clientId, I employeeId, const std::vector<I>& sessionIds,
                                     const S& invoiceNumber, const S& issueDate, const S& dueDate,
                                     const S& currency, I taxMinor, I discountMinor,
                                     const S& notes) {
    if (sessionIds.empty()) throw std::runtime_error("Select at least one billable session");
    S num = trim(invoiceNumber).empty() ? generateNextInvoiceNumber() : trim(invoiceNumber);
    S cur = currency.empty() ? "USD" : toUpper(currency);

    db_.beginImmediate();
    try {
        I subtotal = 0;
        std::vector<InvoiceItem> items;
        for (I sid : sessionIds) {
            auto rows = db_.query(
                "SELECT s.id,s.paid,s.rate,s.billable,COALESCE(p.name,''),COALESCE(t.name,''),COALESCE(s.notes,'') "
                "FROM sessions s "
                "LEFT JOIN projects p ON p.id=s.project_id "
                "LEFT JOIN tasks t ON t.id=s.task_id WHERE s.id=?",
                {std::to_string(sid)});
            if (rows.empty()) continue;
            const auto& r = rows[0];
            bool bill = parseLongSafe(r[3], 1) != 0;
            if (!bill) continue;
            I paidSec = parseLongSafe(r[1]);
            I rate = parseLongSafe(r[2]);
            I amt = EarningsEngine::computeHourlyMinor(paidSec, rate);
            InvoiceItem it;
            it.sessionId = sid;
            it.quantityHours = static_cast<double>(paidSec) / 3600.0;
            it.unitRateMinor = rate;
            it.amountMinor = amt;
            it.description = r[4] + (r[5].empty() ? "" : " - " + r[5]) +
                             (r[6].empty() ? "" : " (" + r[6] + ")");
            if (trim(it.description).empty()) it.description = "Session #" + std::to_string(sid);
            subtotal += amt;
            items.push_back(it);
        }
        if (items.empty()) throw std::runtime_error("No billable sessions found in selection");
        I total = std::max<I>(0, subtotal + taxMinor - discountMinor);

        S sql = "INSERT INTO invoices(invoice_number,client_id,employee_id,issue_date,due_date,"
                "currency,subtotal_minor,tax_minor,discount_minor,total_minor,paid_minor,status,notes) "
                "VALUES(?,";
        std::vector<S> args = {num};
        if (clientId > 0) { sql += "?,"; args.push_back(std::to_string(clientId)); } else sql += "NULL,";
        if (employeeId > 0) { sql += "?,"; args.push_back(std::to_string(employeeId)); } else sql += "NULL,";
        sql += "?,?,?,?,?,?,?,?,?,?)";
        args.push_back(issueDate);
        args.push_back(dueDate);
        args.push_back(cur);
        args.push_back(std::to_string(subtotal));
        args.push_back(std::to_string(taxMinor));
        args.push_back(std::to_string(discountMinor));
        args.push_back(std::to_string(total));
        args.push_back("0");
        args.push_back("unpaid");
        args.push_back(notes);
        db_.run(sql, args);
        I invId = db_.lastInsertId();

        for (const auto& it : items) {
            db_.run("INSERT INTO invoice_items(invoice_id,session_id,description,quantity_hours,"
                    "unit_rate_minor,amount_minor) VALUES(?,?,?,?,?,?)",
                    {std::to_string(invId), std::to_string(it.sessionId), it.description,
                     std::to_string(it.quantityHours), std::to_string(it.unitRateMinor),
                     std::to_string(it.amountMinor)});
        }
        db_.commit();
        db_.audit("CREATE", "invoice", invId, "", num + " total=" + formatMoney(total, cur));
        return invId;
    } catch (...) {
        db_.rollback();
        throw;
    }
}

I InvoiceManager::addPayment(I invoiceId, I amountMinor, const S& method,
                             const S& reference, const S& notes, I paidUtc) {
    if (amountMinor <= 0) throw std::runtime_error("Payment amount must be positive");
    Invoice inv = getById(invoiceId);
    I when = paidUtc > 0 ? paidUtc : utcSeconds();
    db_.run("INSERT INTO invoice_payments(invoice_id,paid_utc,amount_minor,method,reference,notes) "
            "VALUES(?,?,?,?,?,?)",
            {std::to_string(invoiceId), std::to_string(when), std::to_string(amountMinor),
             method, reference, notes});
    I payId = db_.lastInsertId();
    I newPaid = inv.paidMinor + amountMinor;
    S newStatus = (newPaid >= inv.totalMinor) ? "paid" : "partial";
    db_.run("UPDATE invoices SET paid_minor=?, status=? WHERE id=?",
            {std::to_string(newPaid), newStatus, std::to_string(invoiceId)});
    db_.audit("PAYMENT", "invoice", invoiceId, inv.status,
              newStatus + " +" + formatMoney(amountMinor, inv.currency));
    return payId;
}

void InvoiceManager::refreshStatuses(const S& todayYmd) {
    db_.run("UPDATE invoices SET status='overdue' "
            "WHERE status IN ('unpaid','partial') AND due_date<>'' AND due_date<?",
            {todayYmd});
}

void InvoiceManager::deleteInvoice(I invoiceId) {
    db_.run("DELETE FROM invoices WHERE id=?", {std::to_string(invoiceId)});
    db_.audit("DELETE", "invoice", invoiceId, "", "");
}

Invoice InvoiceManager::getById(I invoiceId) {
    auto rows = db_.query(
        "SELECT i.id,i.invoice_number,COALESCE(i.client_id,0),COALESCE(c.name,''),"
        "COALESCE(i.employee_id,0),COALESCE(e.name,''),i.issue_date,i.due_date,"
        "i.currency,i.subtotal_minor,i.tax_minor,i.discount_minor,i.total_minor,"
        "i.paid_minor,i.status,i.notes "
        "FROM invoices i LEFT JOIN clients c ON c.id=i.client_id "
        "LEFT JOIN employees e ON e.id=i.employee_id WHERE i.id=?",
        {std::to_string(invoiceId)});
    if (rows.empty()) throw std::runtime_error("Invoice not found");
    const auto& r = rows[0];
    Invoice inv;
    inv.id = parseLongSafe(r[0]);
    inv.invoiceNumber = r[1];
    inv.clientId = parseLongSafe(r[2]);
    inv.clientName = r[3];
    inv.employeeId = parseLongSafe(r[4]);
    inv.employeeName = r[5];
    inv.issueDate = r[6];
    inv.dueDate = r[7];
    inv.currency = r[8];
    inv.subtotalMinor = parseLongSafe(r[9]);
    inv.taxMinor = parseLongSafe(r[10]);
    inv.discountMinor = parseLongSafe(r[11]);
    inv.totalMinor = parseLongSafe(r[12]);
    inv.paidMinor = parseLongSafe(r[13]);
    inv.status = r[14];
    inv.notes = r[15];

    for (const auto& ir : db_.query(
             "SELECT id,invoice_id,COALESCE(session_id,0),description,quantity_hours,"
             "unit_rate_minor,amount_minor FROM invoice_items WHERE invoice_id=?",
             {std::to_string(invoiceId)})) {
        InvoiceItem it;
        it.id = parseLongSafe(ir[0]);
        it.invoiceId = parseLongSafe(ir[1]);
        it.sessionId = parseLongSafe(ir[2]);
        it.description = ir[3];
        it.quantityHours = parseDoubleSafe(ir[4]);
        it.unitRateMinor = parseLongSafe(ir[5]);
        it.amountMinor = parseLongSafe(ir[6]);
        inv.items.push_back(it);
    }

    for (const auto& pr : db_.query(
             "SELECT id,invoice_id,paid_utc,amount_minor,method,reference,notes "
             "FROM invoice_payments WHERE invoice_id=? ORDER BY paid_utc ASC",
             {std::to_string(invoiceId)})) {
        InvoicePayment p;
        p.id = parseLongSafe(pr[0]);
        p.invoiceId = parseLongSafe(pr[1]);
        p.paidUtc = parseLongSafe(pr[2]);
        p.amountMinor = parseLongSafe(pr[3]);
        p.method = pr[4];
        p.reference = pr[5];
        p.notes = pr[6];
        inv.payments.push_back(p);
    }
    return inv;
}

std::vector<Invoice> InvoiceManager::list(const S& statusFilter) {
    S sql = "SELECT i.id,i.invoice_number,COALESCE(i.client_id,0),COALESCE(c.name,''),"
            "COALESCE(i.employee_id,0),COALESCE(e.name,''),i.issue_date,i.due_date,"
            "i.currency,i.subtotal_minor,i.tax_minor,i.discount_minor,i.total_minor,"
            "i.paid_minor,i.status,i.notes "
            "FROM invoices i LEFT JOIN clients c ON c.id=i.client_id "
            "LEFT JOIN employees e ON e.id=i.employee_id WHERE 1=1";
    std::vector<S> args;
    if (!trim(statusFilter).empty()) {
        sql += " AND i.status=?";
        args.push_back(statusFilter);
    }
    sql += " ORDER BY i.id DESC";
    std::vector<Invoice> out;
    for (const auto& r : db_.query(sql, args)) {
        Invoice inv;
        inv.id = parseLongSafe(r[0]);
        inv.invoiceNumber = r[1];
        inv.clientId = parseLongSafe(r[2]);
        inv.clientName = r[3];
        inv.employeeId = parseLongSafe(r[4]);
        inv.employeeName = r[5];
        inv.issueDate = r[6];
        inv.dueDate = r[7];
        inv.currency = r[8];
        inv.subtotalMinor = parseLongSafe(r[9]);
        inv.taxMinor = parseLongSafe(r[10]);
        inv.discountMinor = parseLongSafe(r[11]);
        inv.totalMinor = parseLongSafe(r[12]);
        inv.paidMinor = parseLongSafe(r[13]);
        inv.status = r[14];
        inv.notes = r[15];
        out.push_back(inv);
    }
    return out;
}

S InvoiceManager::renderPrintableHtml(I invoiceId) {
    Invoice inv = getById(invoiceId);
    I balance = std::max<I>(0, inv.totalMinor - inv.paidMinor);
    std::ostringstream os;
    os << "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Invoice "
       << escapeHtml(inv.invoiceNumber) << "</title><style>"
       << "body{font-family:Segoe UI,Arial,sans-serif;max-width:800px;margin:28px auto;color:#111827;}"
       << ".hdr{display:flex;justify-content:space-between;border-bottom:2px solid #2563EB;padding-bottom:12px;margin-bottom:20px;}"
       << "table{width:100%;border-collapse:collapse;margin:16px 0;font-size:13px;}"
       << "th,td{border-bottom:1px solid #E5E7EB;padding:8px;text-align:left;}"
       << "th{background:#F3F4F6;}.r{text-align:right;}"
       << ".sum{width:300px;margin-left:auto;font-size:13px;}"
       << ".grand{font-size:16px;font-weight:700;color:#2563EB;}"
       << "</style></head><body><div class='hdr'><div>"
       << "<h1 style='margin:0;'>INVOICE</h1><div>" << escapeHtml(inv.invoiceNumber) << "</div></div>"
       << "<div style='text-align:right;'><strong>" << escapeHtml(inv.employeeName.empty() ? GEO_APP_NAME : inv.employeeName)
       << "</strong><br>Issue: " << escapeHtml(inv.issueDate)
       << "<br>Due: " << escapeHtml(inv.dueDate)
       << "<br>Status: <strong>" << escapeHtml(toUpper(inv.status)) << "</strong></div></div>"
       << "<p><strong>Bill To:</strong> " << escapeHtml(inv.clientName.empty() ? "Client" : inv.clientName) << "</p>"
       << "<table><thead><tr><th>Description</th><th class='r'>Hours</th><th class='r'>Rate</th><th class='r'>Amount</th></tr></thead><tbody>";
    for (const auto& it : inv.items) {
        char hbuf[32];
        std::snprintf(hbuf, sizeof(hbuf), "%.2f", it.quantityHours);
        os << "<tr><td>" << escapeHtml(it.description) << "</td>"
           << "<td class='r'>" << hbuf << "</td>"
           << "<td class='r'>" << escapeHtml(formatMoney(it.unitRateMinor, inv.currency)) << "</td>"
           << "<td class='r'>" << escapeHtml(formatMoney(it.amountMinor, inv.currency)) << "</td></tr>";
    }
    os << "</tbody></table><table class='sum'>"
       << "<tr><td>Subtotal</td><td class='r'>" << escapeHtml(formatMoney(inv.subtotalMinor, inv.currency)) << "</td></tr>"
       << "<tr><td>Tax</td><td class='r'>" << escapeHtml(formatMoney(inv.taxMinor, inv.currency)) << "</td></tr>"
       << "<tr><td>Discount</td><td class='r'>-" << escapeHtml(formatMoney(inv.discountMinor, inv.currency)) << "</td></tr>"
       << "<tr class='grand'><td>Total</td><td class='r'>" << escapeHtml(formatMoney(inv.totalMinor, inv.currency)) << "</td></tr>"
       << "<tr><td>Paid</td><td class='r'>" << escapeHtml(formatMoney(inv.paidMinor, inv.currency)) << "</td></tr>"
       << "<tr><td><strong>Balance Due</strong></td><td class='r'><strong>"
       << escapeHtml(formatMoney(balance, inv.currency)) << "</strong></td></tr></table>";
    if (!inv.notes.empty()) os << "<p><strong>Notes:</strong> " << escapeHtml(inv.notes) << "</p>";
    os << "</body></html>";
    return os.str();
}

} // namespace geo
