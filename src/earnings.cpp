#include "core.hpp"
#include "finance.hpp"
#include <cmath>
#include <limits>

// Legacy v1 global function preserved for backwards compatibility
I earnings(I seconds, I rate) {
    return geo::EarningsEngine::computeHourlyMinor(seconds, rate);
}

namespace geo {

I EarningsEngine::computeHourlyMinor(I seconds, I rateMinorPerHour) {
    if (seconds < 0 || rateMinorPerHour < 0) {
        throw std::runtime_error("Invalid earnings range: negative value");
    }
    if (rateMinorPerHour > 0 &&
        seconds > (std::numeric_limits<I>::max() - 1800) / rateMinorPerHour) {
        throw std::runtime_error("Invalid earnings range: integer overflow");
    }
    return (seconds * rateMinorPerHour + 1800) / 3600;
}

I EarningsEngine::computeOvertimeMinor(I regularSeconds, I overtimeSeconds,
                                       I rateMinorPerHour, double multiplier) {
    I reg = computeHourlyMinor(regularSeconds, rateMinorPerHour);
    if (overtimeSeconds <= 0) return reg;
    double mult = multiplier < 1.0 ? 1.0 : multiplier;
    I otRate = static_cast<I>(std::llround(static_cast<double>(rateMinorPerHour) * mult));
    I ot = computeHourlyMinor(overtimeSeconds, otRate);
    return reg + ot;
}

I EarningsEngine::computeSalaryPeriodMinor(const S& salaryType, I rateMinor,
                                           I workedSeconds, I expectedSeconds) {
    if (rateMinor < 0) throw std::runtime_error("Rate cannot be negative");
    S st = toLower(trim(salaryType));
    if (st == "hourly" || st.empty()) {
        return computeHourlyMinor(workedSeconds, rateMinor);
    }
    if (st == "fixed") {
        return rateMinor;
    }
    // Daily, weekly, monthly salaried proration based on expected period seconds
    if (expectedSeconds <= 0) return rateMinor;
    long double ratio = static_cast<long double>(workedSeconds) / static_cast<long double>(expectedSeconds);
    if (ratio < 0.0L) ratio = 0.0L;
    return static_cast<I>(std::llround(static_cast<long double>(rateMinor) * ratio));
}

EarningsBreakdown EarningsEngine::calculate(const S& salaryType, I rateMinor, const S& currency,
                                            I regularSeconds, I overtimeSeconds,
                                            I paidBreakSeconds, I unpaidBreakSeconds,
                                            double overtimeMultiplier,
                                            I bonusesMinor, I deductionsMinor,
                                            bool paidBreaksBillable) const {
    EarningsBreakdown b;
    b.currency = currency.empty() ? "USD" : toUpper(currency);
    b.regularSeconds = std::max<I>(0, regularSeconds);
    b.overtimeSeconds = std::max<I>(0, overtimeSeconds);
    b.paidBreakSeconds = std::max<I>(0, paidBreakSeconds);
    b.unpaidBreakSeconds = std::max<I>(0, unpaidBreakSeconds);

    I payableReg = b.regularSeconds + (paidBreaksBillable ? b.paidBreakSeconds : 0);
    b.totalSeconds = b.regularSeconds + b.overtimeSeconds + b.paidBreakSeconds + b.unpaidBreakSeconds;
    b.billableSeconds = payableReg + b.overtimeSeconds;

    S st = toLower(trim(salaryType));
    if (st == "hourly" || st.empty()) {
        b.baseEarningsMinor = computeHourlyMinor(payableReg, rateMinor);
        I otRate = static_cast<I>(std::llround(static_cast<double>(rateMinor) * std::max(1.0, overtimeMultiplier)));
        b.overtimeEarningsMinor = computeHourlyMinor(b.overtimeSeconds, otRate);
    } else if (st == "daily") {
        b.baseEarningsMinor = computeSalaryPeriodMinor("daily", rateMinor, payableReg, 8 * 3600);
        I equivHr = rateMinor / 8;
        I otRate = static_cast<I>(std::llround(static_cast<double>(equivHr) * std::max(1.0, overtimeMultiplier)));
        b.overtimeEarningsMinor = computeHourlyMinor(b.overtimeSeconds, otRate);
    } else if (st == "weekly") {
        b.baseEarningsMinor = computeSalaryPeriodMinor("weekly", rateMinor, payableReg, 40 * 3600);
        I equivHr = rateMinor / 40;
        I otRate = static_cast<I>(std::llround(static_cast<double>(equivHr) * std::max(1.0, overtimeMultiplier)));
        b.overtimeEarningsMinor = computeHourlyMinor(b.overtimeSeconds, otRate);
    } else if (st == "monthly") {
        b.baseEarningsMinor = computeSalaryPeriodMinor("monthly", rateMinor, payableReg, 160 * 3600);
        I equivHr = rateMinor / 160;
        I otRate = static_cast<I>(std::llround(static_cast<double>(equivHr) * std::max(1.0, overtimeMultiplier)));
        b.overtimeEarningsMinor = computeHourlyMinor(b.overtimeSeconds, otRate);
    } else {
        b.baseEarningsMinor = rateMinor;
        b.overtimeEarningsMinor = 0;
    }

    b.bonusesMinor = std::max<I>(0, bonusesMinor);
    b.deductionsMinor = std::max<I>(0, deductionsMinor);
    b.grossEarningsMinor = b.baseEarningsMinor + b.overtimeEarningsMinor + b.bonusesMinor;
    b.netEarningsMinor = std::max<I>(0, b.grossEarningsMinor - b.deductionsMinor);
    return b;
}

void EarningsEngine::setExchangeRate(const S& fromCurrency, const S& toCurrency, double rate) {
    if (rate <= 0.0) throw std::runtime_error("Exchange rate must be positive");
    db_.run("INSERT OR REPLACE INTO exchange_rates(from_currency,to_currency,rate,updated_utc) "
            "VALUES(?,?,?,?)",
            {toUpper(trim(fromCurrency)), toUpper(trim(toCurrency)),
             std::to_string(rate), std::to_string(utcSeconds())});
}

double EarningsEngine::getExchangeRate(const S& fromCurrency, const S& toCurrency) const {
    S f = toUpper(trim(fromCurrency));
    S t = toUpper(trim(toCurrency));
    if (f == t) return 1.0;
    auto r = db_.query("SELECT rate FROM exchange_rates WHERE from_currency=? AND to_currency=?", {f, t});
    if (!r.empty()) return parseDoubleSafe(r[0][0], 1.0);
    // Check inverse
    auto inv = db_.query("SELECT rate FROM exchange_rates WHERE from_currency=? AND to_currency=?", {t, f});
    if (!inv.empty()) {
        double v = parseDoubleSafe(inv[0][0], 0.0);
        if (v > 0.0) return 1.0 / v;
    }
    // Pivot through USD if available
    if (f != "USD" && t != "USD") {
        auto r1 = db_.query("SELECT rate FROM exchange_rates WHERE from_currency='USD' AND to_currency=?", {f});
        auto r2 = db_.query("SELECT rate FROM exchange_rates WHERE from_currency='USD' AND to_currency=?", {t});
        if (!r1.empty() && !r2.empty()) {
            double v1 = parseDoubleSafe(r1[0][0], 0.0);
            double v2 = parseDoubleSafe(r2[0][0], 0.0);
            if (v1 > 0.0 && v2 > 0.0) return v2 / v1;
        }
    }
    throw std::runtime_error("No manual exchange rate configured for " + f + " -> " + t);
}

I EarningsEngine::convertMinor(I amountMinor, const S& fromCurrency, const S& toCurrency) const {
    S f = toUpper(trim(fromCurrency));
    S t = toUpper(trim(toCurrency));
    if (f == t) return amountMinor;
    double rate = getExchangeRate(f, t);
    double fromScale = static_cast<double>(currencyScale(f));
    double toScale = static_cast<double>(currencyScale(t));
    double major = static_cast<double>(amountMinor) / fromScale;
    double convertedMajor = major * rate;
    return static_cast<I>(std::llround(convertedMajor * toScale));
}

I EarningsEngine::createPayrollPeriod(const PayrollPeriod& p) {
    if (trim(p.name).empty()) throw std::runtime_error("Payroll period name required");
    db_.run("INSERT INTO payroll_periods(name,period_type,start_date,end_date,status) VALUES(?,?,?,?,?)",
            {trim(p.name), p.periodType, p.startDate, p.endDate, p.status.empty() ? "open" : p.status});
    return db_.lastInsertId();
}

void EarningsEngine::updatePayrollPeriodStatus(I id, const S& status) {
    db_.run("UPDATE payroll_periods SET status=? WHERE id=?", {status, std::to_string(id)});
}

std::vector<PayrollPeriod> EarningsEngine::listPayrollPeriods() {
    auto rows = db_.query("SELECT id,name,period_type,start_date,end_date,status FROM payroll_periods ORDER BY start_date DESC");
    std::vector<PayrollPeriod> out;
    for (const auto& r : rows) {
        PayrollPeriod p;
        p.id = parseLongSafe(r[0]);
        p.name = r[1];
        p.periodType = r[2];
        p.startDate = r[3];
        p.endDate = r[4];
        p.status = r[5];
        out.push_back(p);
    }
    return out;
}

EarningsBreakdown EarningsEngine::calculateForEmployeeRange(I employeeId, I startUtc, I endUtc,
                                                            I weeklyThresholdSeconds,
                                                            I bonusesMinor, I deductionsMinor) {
    auto erows = db_.query("SELECT salary_type,rate,currency,overtime_multiplier FROM employees WHERE id=?",
                           {std::to_string(employeeId)});
    S salType = "hourly", cur = "USD";
    I empRate = 0;
    double otMult = 1.5;
    if (!erows.empty()) {
        salType = erows[0][0].empty() ? "hourly" : erows[0][0];
        empRate = parseLongSafe(erows[0][1]);
        cur = erows[0][2].empty() ? "USD" : erows[0][2];
        otMult = parseDoubleSafe(erows[0][3], 1.5);
    }

    auto srows = db_.query(
        "SELECT paid,paid_breaks,unpaid_breaks,billable,rate,currency "
        "FROM sessions WHERE employee_id=? AND ended IS NOT NULL AND started>=? AND started<=?",
        {std::to_string(employeeId), std::to_string(startUtc), std::to_string(endUtc)});

    I billableSec = 0, paidBrk = 0, unpaidBrk = 0;
    I totalBaseMinor = 0;
    for (const auto& r : srows) {
        I pd = parseLongSafe(r[0]);
        I pb = parseLongSafe(r[1]);
        I ub = parseLongSafe(r[2]);
        bool bill = parseLongSafe(r[3], 1) != 0;
        I sRate = parseLongSafe(r[4]);
        S sCur = r[5].empty() ? cur : r[5];
        paidBrk += pb;
        unpaidBrk += ub;
        if (bill) {
            billableSec += pd;
            I useRate = sRate > 0 ? sRate : empRate;
            if (salType == "hourly") {
                I amt = computeHourlyMinor(pd, useRate);
                if (sCur != cur) {
                    try { amt = convertMinor(amt, sCur, cur); } catch (...) {}
                }
                totalBaseMinor += amt;
            }
        }
    }

    I regSec = billableSec;
    I otSec = 0;
    if (weeklyThresholdSeconds > 0 && billableSec > weeklyThresholdSeconds) {
        regSec = weeklyThresholdSeconds;
        otSec = billableSec - weeklyThresholdSeconds;
    }

    EarningsBreakdown b = calculate(salType, empRate, cur, regSec, otSec, paidBrk, unpaidBrk,
                                    otMult, bonusesMinor, deductionsMinor, true);
    if (salType == "hourly" && totalBaseMinor > 0 && otSec == 0) {
        // Preserve exact historical per-session rates without retroactively altering past earnings
        b.baseEarningsMinor = totalBaseMinor;
        b.grossEarningsMinor = b.baseEarningsMinor + b.overtimeEarningsMinor + b.bonusesMinor;
        b.netEarningsMinor = std::max<I>(0, b.grossEarningsMinor - b.deductionsMinor);
    }
    return b;
}

} // namespace geo
