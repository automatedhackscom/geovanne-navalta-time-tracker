#pragma once

#include "core.hpp"
#include "models.hpp"

namespace geo {

class EarningsEngine {
public:
    explicit EarningsEngine(DB& db) : db_(db) {}

    // Safe integer arithmetic in minor currency units (no float rounding loss)
    static I computeHourlyMinor(I seconds, I rateMinorPerHour);
    static I computeOvertimeMinor(I regularSeconds, I overtimeSeconds,
                                  I rateMinorPerHour, double multiplier);
    static I computeSalaryPeriodMinor(const S& salaryType, I rateMinor,
                                      I workedSeconds, I expectedSeconds);

    EarningsBreakdown calculate(const S& salaryType, I rateMinor, const S& currency,
                                I regularSeconds, I overtimeSeconds,
                                I paidBreakSeconds, I unpaidBreakSeconds,
                                double overtimeMultiplier = 1.5,
                                I bonusesMinor = 0, I deductionsMinor = 0,
                                bool paidBreaksBillable = true) const;

    // Manual exchange rates (never presented as live market rates)
    void setExchangeRate(const S& fromCurrency, const S& toCurrency, double rate);
    double getExchangeRate(const S& fromCurrency, const S& toCurrency) const;
    I convertMinor(I amountMinor, const S& fromCurrency, const S& toCurrency) const;

    // Payroll Periods
    I createPayrollPeriod(const PayrollPeriod& p);
    void updatePayrollPeriodStatus(I id, const S& status);
    std::vector<PayrollPeriod> listPayrollPeriods();

    // Calculate total earnings across sessions in a range for an employee
    EarningsBreakdown calculateForEmployeeRange(I employeeId, I startUtc, I endUtc,
                                                I weeklyThresholdSeconds = 40 * 3600,
                                                I bonusesMinor = 0, I deductionsMinor = 0);

private:
    DB& db_;
};

class InvoiceManager {
public:
    explicit InvoiceManager(DB& db) : db_(db) {}

    S generateNextInvoiceNumber(const S& prefix = "INV-");
    I createFromSessions(I clientId, I employeeId, const std::vector<I>& sessionIds,
                         const S& invoiceNumber, const S& issueDate, const S& dueDate,
                         const S& currency, I taxMinor = 0, I discountMinor = 0,
                         const S& notes = "");
    I addPayment(I invoiceId, I amountMinor, const S& method,
                 const S& reference = "", const S& notes = "", I paidUtc = 0);
    void refreshStatuses(const S& todayYmd);
    void deleteInvoice(I invoiceId);
    Invoice getById(I invoiceId);
    std::vector<Invoice> list(const S& statusFilter = "");
    S renderPrintableHtml(I invoiceId);

private:
    DB& db_;
};

} // namespace geo
