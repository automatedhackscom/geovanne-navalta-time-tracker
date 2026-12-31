#include "ui.hpp"
#include "resource_ids.hpp"

#ifdef _WIN32
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace geo {

static const wchar_t* kNavNames[geo_ids::NAV_COUNT] = {
    L"Dashboard", L"Time Tracker", L"Timesheets", L"Employees",
    L"Clients", L"Projects", L"Tasks", L"Activity",
    L"Screenshots", L"Earnings", L"Attendance", L"Reports",
    L"Invoices", L"Backup & Restore", L"Settings", L"About"
};

struct MainUiState {
    AppController* app = nullptr;
    HINSTANCE inst = nullptr;
    HWND hwnd = nullptr;
    HWND navBtns[geo_ids::NAV_COUNT]{};
    HWND lblHeader = nullptr;
    HWND lblClock = nullptr;
    HWND lblTimer = nullptr;
    HWND lblStatus = nullptr;
    HWND cmbEmp = nullptr;
    HWND cmbProj = nullptr;
    HWND cmbTask = nullptr;
    HWND editNotes = nullptr;
    HWND editTags = nullptr;
    HWND chkBillable = nullptr;
    HWND editSearch = nullptr;
    HWND listView = nullptr;
    HWND txtPanel = nullptr;
    HWND btnStart = nullptr, btnPause = nullptr, btnResume = nullptr;
    HWND btnPaidBrk = nullptr, btnUnpaidBrk = nullptr, btnStop = nullptr;
    HWND btnTheme = nullptr, btnFloat = nullptr, btnPomo = nullptr, btnQuick = nullptr;
    HWND btnAction1 = nullptr, btnAction2 = nullptr, btnAction3 = nullptr, btnAction4 = nullptr;
    HWND btnAction5 = nullptr, btnAction6 = nullptr;

    HFONT fontUi = nullptr;
    HFONT fontBold = nullptr;
    HFONT fontTimer = nullptr;
    HBRUSH brSidebar = nullptr;
    HBRUSH brContent = nullptr;

    SystemTray tray;
    FloatingTimer floating;

    int activePage = geo_ids::NAV_DASHBOARD;
    bool darkTheme = false;
    bool idleAlertOpen = false;
    I lastIdleHandled = 0;
    I lastAutoBackupUtc = 0;
    I activeBreakStartUtc = 0;
    bool activeBreakPaid = false;
    I currentSegStartUtc = 0;
    S currentSegState = "working";
    std::vector<I> currentRowIds;
    std::vector<I> empIds, projIds, taskIds;

    void applyThemeBrushes() {
        if (brSidebar) DeleteObject(brSidebar);
        if (brContent) DeleteObject(brContent);
        if (darkTheme) {
            brSidebar = CreateSolidBrush(RGB(17, 24, 39));
            brContent = CreateSolidBrush(RGB(31, 41, 55));
        } else {
            brSidebar = CreateSolidBrush(RGB(241, 245, 249));
            brContent = CreateSolidBrush(RGB(255, 255, 255));
        }
    }

    S getText(HWND h) {
        if (!h) return "";
        int n = GetWindowTextLengthW(h);
        std::wstring w(n + 1, 0);
        GetWindowTextW(h, w.data(), n + 1);
        w.resize(n);
        return toUtf8(w);
    }

    void setText(HWND h, const S& s) {
        if (h) SetWindowTextW(h, toWide(s).c_str());
    }

    I selectedComboId(HWND cmb, const std::vector<I>& ids) {
        int idx = static_cast<int>(SendMessageW(cmb, CB_GETCURSEL, 0, 0));
        if (idx >= 0 && static_cast<size_t>(idx) < ids.size()) return ids[idx];
        return 0;
    }

    I selectedListId() {
        int idx = ListView_GetNextItem(listView, -1, LVNI_SELECTED);
        if (idx >= 0 && static_cast<size_t>(idx) < currentRowIds.size()) return currentRowIds[idx];
        return 0;
    }

    bool promptTextDialog(const wchar_t* title, const wchar_t* label, const S& initial, S& outVal) {
        // Simple modal input box using Win32 controls
        struct DlgCtx {
            S value;
            bool ok = false;
            bool done = false;
            HWND edit = nullptr;
        } ctx;
        ctx.value = initial;

        static bool registered = false;
        const wchar_t* cls = L"GeoPromptInputDlg";
        if (!registered) {
            WNDCLASSW wc{};
            wc.lpfnWndProc = [](HWND d, UINT m, WPARAM w, LPARAM l) -> LRESULT {
                auto* c = reinterpret_cast<DlgCtx*>(GetWindowLongPtrW(d, GWLP_USERDATA));
                if (m == WM_NCCREATE) {
                    c = reinterpret_cast<DlgCtx*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
                    SetWindowLongPtrW(d, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(c));
                } else if (m == WM_COMMAND && c) {
                    if (LOWORD(w) == IDOK) {
                        int n = GetWindowTextLengthW(c->edit);
                        std::wstring ws(n + 1, 0);
                        GetWindowTextW(c->edit, ws.data(), n + 1);
                        ws.resize(n);
                        c->value = toUtf8(ws);
                        c->ok = true;
                        c->done = true;
                        DestroyWindow(d);
                        return 0;
                    } else if (LOWORD(w) == IDCANCEL) {
                        c->done = true;
                        DestroyWindow(d);
                        return 0;
                    }
                } else if (m == WM_CLOSE && c) {
                    c->done = true;
                    DestroyWindow(d);
                    return 0;
                }
                return DefWindowProcW(d, m, w, l);
            };
            wc.hInstance = inst;
            wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = cls;
            RegisterClassW(&wc);
            registered = true;
        }

        RECT pr{};
        GetWindowRect(hwnd, &pr);
        int w = 420, h = 150;
        int x = pr.left + ((pr.right - pr.left) - w) / 2;
        int y = pr.top + ((pr.bottom - pr.top) - h) / 2;

        EnableWindow(hwnd, FALSE);
        HWND dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, cls, title,
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE, x, y, w, h, hwnd, nullptr, inst, &ctx);
        HWND lbl = CreateWindowExW(0, L"STATIC", label, WS_CHILD | WS_VISIBLE,
            16, 14, 376, 20, dlg, nullptr, inst, nullptr);
        ctx.edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", toWide(initial).c_str(),
            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 16, 38, 376, 26, dlg, nullptr, inst, nullptr);
        HWND bOk = CreateWindowExW(0, L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
            220, 78, 80, 28, dlg, (HMENU)IDOK, inst, nullptr);
        HWND bCancel = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            312, 78, 80, 28, dlg, (HMENU)IDCANCEL, inst, nullptr);
        SendMessageW(lbl, WM_SETFONT, (WPARAM)fontUi, TRUE);
        SendMessageW(ctx.edit, WM_SETFONT, (WPARAM)fontUi, TRUE);
        SendMessageW(bOk, WM_SETFONT, (WPARAM)fontUi, TRUE);
        SendMessageW(bCancel, WM_SETFONT, (WPARAM)fontUi, TRUE);
        SetFocus(ctx.edit);

        MSG msg;
        while (!ctx.done && GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
                SendMessageW(dlg, WM_COMMAND, IDOK, 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                SendMessageW(dlg, WM_COMMAND, IDCANCEL, 0);
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        EnableWindow(hwnd, TRUE);
        SetForegroundWindow(hwnd);
        if (ctx.ok) outVal = ctx.value;
        return ctx.ok;
    }

    S saveFileDialog(const wchar_t* filter, const wchar_t* defaultExt, const wchar_t* defaultName) {
        wchar_t path[MAX_PATH]{};
        if (defaultName) wcsncpy_s(path, defaultName, _TRUNCATE);
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = filter;
        ofn.lpstrFile = path;
        ofn.nMaxFile = MAX_PATH;
        ofn.lpstrDefExt = defaultExt;
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (GetSaveFileNameW(&ofn)) return toUtf8(path);
        return "";
    }

    S openFileDialog(const wchar_t* filter) {
        wchar_t path[MAX_PATH]{};
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = filter;
        ofn.lpstrFile = path;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
        if (GetOpenFileNameW(&ofn)) return toUtf8(path);
        return "";
    }

    void reloadCombos() {
        I prevEmp = selectedComboId(cmbEmp, empIds);
        I prevProj = selectedComboId(cmbProj, projIds);
        I prevTask = selectedComboId(cmbTask, taskIds);

        SendMessageW(cmbEmp, CB_RESETCONTENT, 0, 0);
        empIds.clear();
        int selE = 0;
        for (const auto& e : app->employees().list("", false)) {
            SendMessageW(cmbEmp, CB_ADDSTRING, 0, (LPARAM)toWide(e.fullName).c_str());
            if (e.id == prevEmp || (prevEmp == 0 && e.id == app->activeEmployeeId())) selE = static_cast<int>(empIds.size());
            empIds.push_back(e.id);
        }
        if (!empIds.empty()) SendMessageW(cmbEmp, CB_SETCURSEL, selE, 0);

        SendMessageW(cmbProj, CB_RESETCONTENT, 0, 0);
        projIds.clear();
        int selP = 0;
        SendMessageW(cmbProj, CB_ADDSTRING, 0, (LPARAM)L"(No Project)");
        projIds.push_back(0);
        for (const auto& p : app->projects().list("", false)) {
            S label = (p.favorite ? "[*] " : "") + p.name;
            SendMessageW(cmbProj, CB_ADDSTRING, 0, (LPARAM)toWide(label).c_str());
            if (p.id == prevProj) selP = static_cast<int>(projIds.size());
            projIds.push_back(p.id);
        }
        SendMessageW(cmbProj, CB_SETCURSEL, selP, 0);

        SendMessageW(cmbTask, CB_RESETCONTENT, 0, 0);
        taskIds.clear();
        int selT = 0;
        SendMessageW(cmbTask, CB_ADDSTRING, 0, (LPARAM)L"(No Task)");
        taskIds.push_back(0);
        for (const auto& t : app->tasks().list(0, "", false)) {
            S label = (t.favorite ? "[*] " : "") + t.name;
            SendMessageW(cmbTask, CB_ADDSTRING, 0, (LPARAM)toWide(label).c_str());
            if (t.id == prevTask) selT = static_cast<int>(taskIds.size());
            taskIds.push_back(t.id);
        }
        SendMessageW(cmbTask, CB_SETCURSEL, selT, 0);
    }

    void clearListColumns() {
        ListView_DeleteAllItems(listView);
        currentRowIds.clear();
        HWND hdr = ListView_GetHeader(listView);
        int count = hdr ? Header_GetItemCount(hdr) : 0;
        for (int i = count - 1; i >= 0; --i) {
            ListView_DeleteColumn(listView, i);
        }
    }

    void addColumn(int idx, const wchar_t* title, int width) {
        LVCOLUMNW col{};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        col.cx = width;
        col.pszText = const_cast<wchar_t*>(title);
        col.iSubItem = idx;
        ListView_InsertColumn(listView, idx, &col);
    }

    void addRow(I id, const std::vector<S>& cols) {
        if (cols.empty()) return;
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = ListView_GetItemCount(listView);
        std::wstring first = toWide(cols[0]);
        it.pszText = first.data();
        int idx = ListView_InsertItem(listView, &it);
        for (size_t c = 1; c < cols.size(); ++c) {
            std::wstring val = toWide(cols[c]);
            ListView_SetItemText(listView, idx, static_cast<int>(c), val.data());
        }
        currentRowIds.push_back(id);
    }

    void setActionLabels(const wchar_t* a1, const wchar_t* a2, const wchar_t* a3,
                         const wchar_t* a4, const wchar_t* a5, const wchar_t* a6) {
        auto cfg = [](HWND b, const wchar_t* lbl) {
            if (lbl && lbl[0]) { SetWindowTextW(b, lbl); ShowWindow(b, SW_SHOW); }
            else ShowWindow(b, SW_HIDE);
        };
        cfg(btnAction1, a1); cfg(btnAction2, a2); cfg(btnAction3, a3);
        cfg(btnAction4, a4); cfg(btnAction5, a5); cfg(btnAction6, a6);
    }

    void refreshLiveSummary() {
        I now = utcSeconds();
        S tz1 = app->settings().get("primary_timezone", "Asia/Manila");
        S tz2 = app->settings().get("secondary_timezone", "UTC");
        S clockLine = tz1 + ": " + AttendanceManager::formatTimezoneClock(now, tz1) +
                      "   |   " + tz2 + ": " + AttendanceManager::formatTimezoneClock(now, tz2);
        setText(lblClock, clockLine);

        S tStr = formatDuration(app->timer().elapsed());
        setText(lblTimer, tStr);

        S statusLine = S("Status: ") + Timer::stateName(app->timer().state) +
                       "  |  Billable: " + formatDuration(app->timer().billable()) +
                       "  |  Break: " + formatDuration(app->timer().breakTime()) +
                       "  |  Idle: " + formatDuration(app->timer().idleTimeMs() / 1000);
        if (app->pomodoro().phase != PomodoroTimer::Idle) {
            statusLine += S("  |  Pomodoro: ") + app->pomodoro().phaseName() + " " +
                          formatDuration(app->pomodoro().remainingSeconds());
        }
        setText(lblStatus, statusLine);

        S projName = "No active project";
        I pid = selectedComboId(cmbProj, projIds);
        if (pid > 0) {
            try { projName = app->projects().getById(pid).name; } catch (...) {}
        }
        floating.updateDisplay(projName, tStr, Timer::stateName(app->timer().state),
                               app->timer().state == Timer::Paused);

        std::wstring tip = L"Geo Time Tracker - " + toWide(tStr) + L" (" + toWide(Timer::stateName(app->timer().state)) + L")";
        tray.updateTooltip(tip.c_str());
    }

    void refreshCurrentPage() {
        setText(lblHeader, toUtf8(kNavNames[activePage]));
        S search = getText(editSearch);
        clearListColumns();
        ShowWindow(listView, SW_SHOW);
        ShowWindow(txtPanel, SW_HIDE);
        I now = utcSeconds();
        std::tm lt = toLocalTm(now);
        lt.tm_hour = 0; lt.tm_min = 0; lt.tm_sec = 0;
        I dayStart = fromLocalTm(lt);
        I weekStart = dayStart - static_cast<I>(lt.tm_wday) * 86400;
        I monthStart = dayStart - static_cast<I>(lt.tm_mday - 1) * 86400;
        I empId = selectedComboId(cmbEmp, empIds);

        switch (activePage) {
            case geo_ids::NAV_DASHBOARD: {
                ShowWindow(listView, SW_HIDE);
                ShowWindow(txtPanel, SW_SHOW);
                setActionLabels(L"Clock In", L"Clock Out", L"EOD Report", L"Quick Launch", L"Budget Alerts", L"Refresh");
                auto dTot = app->sessions().totalsForRange(dayStart, now + 1, empId);
                auto wTot = app->sessions().totalsForRange(weekStart, now + 1, empId);
                auto mTot = app->sessions().totalsForRange(monthStart, now + 1, empId);
                auto dEarn = app->earnings().calculateForEmployeeRange(empId, dayStart, now + 1, 0);
                auto wEarn = app->earnings().calculateForEmployeeRange(empId, weekStart, now + 1, 40 * 3600);
                int streak = app->attendance().computeWorkStreak(empId, 8 * 3600, now);
                std::ostringstream os;
                os << "GEO TIME TRACKER v" << GEO_APP_VERSION << " — WORKSPACE DASHBOARD\r\n"
                   << "====================================================================\r\n"
                   << "Today Worked:      " << formatDuration(dTot.totalSeconds) << "  (Billable: " << formatDuration(dTot.billableSeconds) << ")\r\n"
                   << "This Week Worked:  " << formatDuration(wTot.totalSeconds) << "  (Billable: " << formatDuration(wTot.billableSeconds) << ")\r\n"
                   << "This Month Worked: " << formatDuration(mTot.totalSeconds) << "  (Billable: " << formatDuration(mTot.billableSeconds) << ")\r\n"
                   << "Today Earnings:    " << formatMoney(dEarn.netEarningsMinor, dEarn.currency) << "\r\n"
                   << "Week Earnings:     " << formatMoney(wEarn.netEarningsMinor, wEarn.currency) << "\r\n"
                   << "Work Streak:       " << streak << " consecutive day(s) meeting target\r\n"
                   << "Breaks Today:      " << formatDuration(dTot.breakSeconds) << "  |  Idle Today: " << formatDuration(dTot.idleSeconds) << "\r\n\r\n"
                   << "Monitoring Status:\r\n"
                   << "  Activity Monitor:  " << (app->activity().isEnabled() ? "ENABLED (Consented)" : "DISABLED (Privacy Default)") << "\r\n"
                   << "  Screenshots:       " << (app->screenshots().isEnabled() ? "ENABLED (Consented)" : "DISABLED (Privacy Default)") << "\r\n\r\n"
                   << "Upcoming Deadlines (Next 14 Days):\r\n";
                auto dl = app->projects().listUpcomingDeadlines(14);
                for (const auto& p : dl) os << "  - " << p.deadline << " | " << p.name << "\r\n";
                if (dl.empty()) os << "  (No upcoming deadlines.)\r\n";
                os << "\r\nRecent Sessions:\r\n";
                SessionFilter rf; rf.limit = 8;
                for (const auto& s : app->sessions().list(rf)) {
                    os << "  #" << s.id << " | " << formatDateTimeLocal(s.startedUtc)
                       << " | " << (s.projectName.empty() ? "(No Project)" : s.projectName)
                       << " | " << formatDuration(s.seconds)
                       << " | " << s.notes << "\r\n";
                }
                setText(txtPanel, os.str());
                break;
            }
            case geo_ids::NAV_TRACKER: {
                setActionLabels(L"Save Template", L"Apply Template", L"Export CSV", L"Export JSON", L"Quick Launch", L"Refresh");
                addColumn(0, L"ID", 50);
                addColumn(1, L"Started (Local)", 145);
                addColumn(2, L"Project", 150);
                addColumn(3, L"Task", 150);
                addColumn(4, L"Duration", 85);
                addColumn(5, L"Billable", 65);
                addColumn(6, L"Notes", 200);
                SessionFilter f; f.limit = 100; f.search = search;
                for (const auto& s : app->sessions().list(f)) {
                    addRow(s.id, {std::to_string(s.id), formatDateTimeLocal(s.startedUtc),
                                  s.projectName, s.taskName, formatDuration(s.seconds),
                                  s.billable ? "Yes" : "No", s.notes});
                }
                break;
            }
            case geo_ids::NAV_TIMESHEETS: {
                setActionLabels(L"Manual Entry", L"Split Session", L"Merge Prev", L"Approve", L"Import CSV", L"Export HTML");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Started", 135);
                addColumn(2, L"Employee", 110);
                addColumn(3, L"Project", 120);
                addColumn(4, L"Duration", 80);
                addColumn(5, L"Billable", 65);
                addColumn(6, L"Status", 80);
                addColumn(7, L"Notes", 180);
                SessionFilter f; f.limit = 300; f.search = search;
                for (const auto& s : app->sessions().list(f)) {
                    addRow(s.id, {std::to_string(s.id), formatDateTimeLocal(s.startedUtc),
                                  s.employeeName, s.projectName, formatDuration(s.seconds),
                                  s.billable ? "Yes" : "No", s.approvalStatus, s.notes});
                }
                break;
            }
            case geo_ids::NAV_EMPLOYEES: {
                setActionLabels(L"Add Employee", L"Edit Rate", L"Archive", L"Delete", L"Refresh", L"");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Name", 160);
                addColumn(2, L"Email", 170);
                addColumn(3, L"Title", 120);
                addColumn(4, L"Type", 80);
                addColumn(5, L"Rate", 110);
                addColumn(6, L"Timezone", 110);
                for (const auto& e : app->employees().list(search, true)) {
                    addRow(e.id, {std::to_string(e.id), e.fullName + (e.archived ? " [Archived]" : ""),
                                  e.email, e.jobTitle, e.salaryType,
                                  formatMoney(e.rateMinor, e.currency), e.employeeTimezone});
                }
                break;
            }
            case geo_ids::NAV_CLIENTS: {
                setActionLabels(L"Add Client", L"Rename", L"Archive", L"Delete", L"Refresh", L"");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Company", 200);
                addColumn(2, L"Contact", 150);
                addColumn(3, L"Email", 180);
                addColumn(4, L"Currency", 75);
                addColumn(5, L"Default Rate", 110);
                for (const auto& c : app->clients().list(search, true)) {
                    addRow(c.id, {std::to_string(c.id), c.companyName + (c.archived ? " [Archived]" : ""),
                                  c.contactPerson, c.email, c.currency,
                                  formatMoney(c.defaultRateMinor, c.currency)});
                }
                break;
            }
            case geo_ids::NAV_PROJECTS: {
                setActionLabels(L"Add Project", L"Toggle Fav", L"Archive", L"Delete", L"Budget Alerts", L"Refresh");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Project", 180);
                addColumn(2, L"Client", 130);
                addColumn(3, L"Tracked", 85);
                addColumn(4, L"Estimated", 85);
                addColumn(5, L"Tasks", 65);
                addColumn(6, L"Deadline", 95);
                addColumn(7, L"Status", 80);
                for (const auto& p : app->projects().list(search, true)) {
                    addRow(p.id, {std::to_string(p.id), (p.favorite ? "* " : "") + p.name,
                                  p.clientName, formatDurationHm(p.trackedSeconds),
                                  formatDurationHm(p.estimatedSeconds),
                                  std::to_string(p.completedTasks) + "/" + std::to_string(p.totalTasks),
                                  p.deadline, p.status});
                }
                break;
            }
            case geo_ids::NAV_TASKS: {
                setActionLabels(L"Add Task", L"Complete", L"Toggle Fav", L"Archive", L"Delete", L"Refresh");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Task", 200);
                addColumn(2, L"Project", 140);
                addColumn(3, L"Priority", 75);
                addColumn(4, L"Actual", 85);
                addColumn(5, L"Done", 60);
                addColumn(6, L"Tags", 130);
                for (const auto& t : app->tasks().list(0, search, true)) {
                    addRow(t.id, {std::to_string(t.id), (t.favorite ? "* " : "") + t.name,
                                  t.projectName, t.priority, formatDurationHm(t.actualSeconds),
                                  t.completed ? "Yes" : "No", t.tags});
                }
                break;
            }
            case geo_ids::NAV_ACTIVITY: {
                setActionLabels(L"Consent/Toggle", L"Add Exclusion", L"View Summary", L"Refresh", L"", L"");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Time (Local)", 145);
                addColumn(2, L"Executable", 180);
                addColumn(3, L"Category", 110);
                addColumn(4, L"Duration", 95);
                for (const auto& a : app->activity().list(monthStart, now + 86400)) {
                    addRow(a.id, {std::to_string(a.id), formatDateTimeLocal(a.startedUtc),
                                  a.executableName, a.category, formatDuration(a.durationSeconds)});
                }
                break;
            }
            case geo_ids::NAV_SCREENSHOTS: {
                setActionLabels(L"Consent/Toggle", L"Capture Now", L"Delete", L"Run Cleanup", L"Refresh", L"");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Captured (Local)", 150);
                addColumn(2, L"Session", 70);
                addColumn(3, L"Blurred", 65);
                addColumn(4, L"Size (KB)", 80);
                addColumn(5, L"File Path", 320);
                for (const auto& s : app->screenshots().list(0, 0)) {
                    addRow(s.id, {std::to_string(s.id), formatDateTimeLocal(s.capturedUtc),
                                  std::to_string(s.sessionId), s.blurred ? "Yes" : "No",
                                  std::to_string(s.fileSizeBytes / 1024), s.filePath});
                }
                break;
            }
            case geo_ids::NAV_EARNINGS: {
                ShowWindow(listView, SW_HIDE);
                ShowWindow(txtPanel, SW_SHOW);
                setActionLabels(L"Set FX Rate", L"Add Payroll", L"Refresh", L"", L"", L"");
                auto dE = app->earnings().calculateForEmployeeRange(empId, dayStart, now + 1, 0);
                auto wE = app->earnings().calculateForEmployeeRange(empId, weekStart, now + 1, 40 * 3600);
                auto mE = app->earnings().calculateForEmployeeRange(empId, monthStart, now + 1, 160 * 3600);
                std::ostringstream os;
                os << "EARNINGS & SALARY CALCULATOR\r\n"
                   << "====================================================================\r\n"
                   << "Today:  Base " << formatMoney(dE.baseEarningsMinor, dE.currency)
                   << " | OT " << formatMoney(dE.overtimeEarningsMinor, dE.currency)
                   << " | Net " << formatMoney(dE.netEarningsMinor, dE.currency) << "\r\n"
                   << "Week:   Base " << formatMoney(wE.baseEarningsMinor, wE.currency)
                   << " | OT " << formatMoney(wE.overtimeEarningsMinor, wE.currency)
                   << " | Net " << formatMoney(wE.netEarningsMinor, wE.currency) << "\r\n"
                   << "Month:  Base " << formatMoney(mE.baseEarningsMinor, mE.currency)
                   << " | OT " << formatMoney(mE.overtimeEarningsMinor, mE.currency)
                   << " | Net " << formatMoney(mE.netEarningsMinor, mE.currency) << "\r\n\r\n"
                   << "Manual Exchange Rates (NOT live market quotes):\r\n";
                for (const auto& r : app->db().query("SELECT from_currency,to_currency,rate FROM exchange_rates ORDER BY from_currency,to_currency")) {
                    os << "  1 " << r[0] << " = " << r[2] << " " << r[1] << "\r\n";
                }
                os << "\r\nPayroll Periods:\r\n";
                for (const auto& p : app->earnings().listPayrollPeriods()) {
                    os << "  #" << p.id << " | " << p.name << " (" << p.periodType << ") "
                       << p.startDate << " to " << p.endDate << " [" << p.status << "]\r\n";
                }
                setText(txtPanel, os.str());
                break;
            }
            case geo_ids::NAV_ATTENDANCE: {
                setActionLabels(L"Clock In", L"Clock Out", L"Add Holiday", L"Refresh", L"", L"");
                addColumn(0, L"ID", 45);
                addColumn(1, L"Date", 95);
                addColumn(2, L"Employee", 140);
                addColumn(3, L"Clock In", 140);
                addColumn(4, L"Clock Out", 140);
                addColumn(5, L"Worked", 85);
                addColumn(6, L"Late (m)", 65);
                addColumn(7, L"Status", 85);
                for (const auto& a : app->attendance().list()) {
                    addRow(a.id, {std::to_string(a.id), a.workDate, a.employeeName,
                                  formatDateTimeLocal(a.clockInUtc),
                                  a.clockOutUtc > 0 ? formatDateTimeLocal(a.clockOutUtc) : "Active",
                                  formatDuration(a.workedSeconds), std::to_string(a.lateMinutes), a.status});
                }
                break;
            }
            case geo_ids::NAV_REPORTS: {
                ShowWindow(listView, SW_HIDE);
                ShowWindow(txtPanel, SW_SHOW);
                setActionLabels(L"Export CSV", L"Export JSON", L"Export TXT", L"Export HTML", L"Print", L"EOD Summary");
                std::ostringstream os;
                os << app->reports().generateSummaryText(monthStart, now + 1, empId) << "\r\n"
                   << app->reports().generateClientEarningsText(monthStart, now + 1) << "\r\n"
                   << app->reports().generateProjectProfitabilityText(monthStart, now + 1) << "\r\n"
                   << app->reports().generateOvertimeText(monthStart, now + 1) << "\r\n"
                   << app->reports().generateActivityText(monthStart, now + 1, empId) << "\r\n"
                   << app->reports().generateIdleText(monthStart, now + 1, empId);
                setText(txtPanel, os.str());
                break;
            }
            case geo_ids::NAV_INVOICES: {
                setActionLabels(L"New From Billable", L"Add Payment", L"Export HTML", L"Print", L"Delete", L"Refresh");
                app->invoices().refreshStatuses(formatDateLocal(now));
                addColumn(0, L"ID", 45);
                addColumn(1, L"Invoice #", 130);
                addColumn(2, L"Client", 150);
                addColumn(3, L"Issue", 90);
                addColumn(4, L"Due", 90);
                addColumn(5, L"Total", 110);
                addColumn(6, L"Paid", 110);
                addColumn(7, L"Status", 80);
                for (const auto& inv : app->invoices().list()) {
                    addRow(inv.id, {std::to_string(inv.id), inv.invoiceNumber, inv.clientName,
                                    inv.issueDate, inv.dueDate,
                                    formatMoney(inv.totalMinor, inv.currency),
                                    formatMoney(inv.paidMinor, inv.currency), inv.status});
                }
                break;
            }
            case geo_ids::NAV_BACKUP: {
                ShowWindow(listView, SW_HIDE);
                ShowWindow(txtPanel, SW_SHOW);
                setActionLabels(L"Backup Now", L"Restore", L"Export JSON", L"DB Health", L"Cleanup", L"Refresh");
                DatabaseHealth h = inspectDatabaseHealth(app->db());
                StorageSummary st = app->diagnostics().computeStorageSummary(
                    (fs::path(app->dataRoot()) / "tracker.db").string(),
                    (fs::path(app->dataRoot()) / "screenshots").string(),
                    (fs::path(app->dataRoot()) / "backups").string(),
                    (fs::path(app->dataRoot()) / "exports").string());
                std::ostringstream os;
                os << "DATABASE HEALTH & STORAGE MANAGEMENT CENTER\r\n"
                   << "====================================================================\r\n"
                   << "Database Path:    " << h.path << "\r\n"
                   << "Schema Version:   " << h.schemaVersion << "\r\n"
                   << "Integrity Check:  " << h.integrityStatus << "\r\n"
                   << "Database Size:    " << (h.fileSizeBytes / 1024) << " KB\r\n"
                   << "Records:          " << h.totalSessions << " sessions, " << h.totalEmployees << " employees, "
                   << h.totalClients << " clients, " << h.totalProjects << " projects, " << h.totalTasks << " tasks\r\n\r\n"
                   << "Storage Usage:\r\n"
                   << "  Backups:        " << st.backupCount << " file(s) (" << (st.backupsBytes / 1024) << " KB)\r\n"
                   << "  Screenshots:    " << st.screenshotCount << " file(s) (" << (st.screenshotsBytes / 1024) << " KB)\r\n"
                   << "  Logs:           " << st.logFileCount << " file(s) (" << (st.logsBytes / 1024) << " KB)\r\n"
                   << "  Exports:        " << (st.exportsBytes / 1024) << " KB\r\n\r\n"
                   << "Recent Backups:\r\n";
                for (const auto& b : app->backups().listBackups()) {
                    os << "  #" << b.id << " | " << formatDateTimeLocal(b.createdUtc)
                       << " | " << b.backupType << " | " << (b.sizeBytes / 1024) << " KB"
                       << " | " << b.integrityStatus << " | " << b.filePath << "\r\n";
                }
                setText(txtPanel, os.str());
                break;
            }
            case geo_ids::NAV_SETTINGS: {
                ShowWindow(listView, SW_HIDE);
                ShowWindow(txtPanel, SW_SHOW);
                setActionLabels(L"Toggle Theme", L"Toggle Startup", L"Export Settings", L"Import Settings", L"View Logs", L"Privacy Reset");
                std::ostringstream os;
                os << "SETTINGS & PRIVACY CONTROL CENTER\r\n"
                   << "====================================================================\r\n"
                   << "Storage Mode:     " << (app->isPortable() ? "Portable" : "LocalAppData") << "\r\n"
                   << "Data Directory:   " << app->dataRoot() << "\r\n"
                   << "Theme:            " << (darkTheme ? "Dark" : "Light") << "\r\n"
                   << "Windows Startup:  " << (SettingsManager::isWindowsAutoStartEnabled() ? "Enabled" : "Disabled (Default)") << "\r\n"
                   << "Activity Monitor: " << (app->activity().isEnabled() ? "ENABLED" : "DISABLED")
                   << " (Consent: " << (app->activity().isConsented() ? "Granted" : "Not Granted") << ")\r\n"
                   << "Screenshots:      " << (app->screenshots().isEnabled() ? "ENABLED" : "DISABLED")
                   << " (Consent: " << (app->screenshots().isConsented() ? "Granted" : "Not Granted") << ")\r\n\r\n"
                   << "All Saved Settings:\r\n";
                for (const auto& kv : app->settings().getAll()) {
                    os << "  " << kv.first << " = " << kv.second << "\r\n";
                }
                setText(txtPanel, os.str());
                break;
            }
            case geo_ids::NAV_ABOUT: {
                ShowWindow(listView, SW_HIDE);
                ShowWindow(txtPanel, SW_SHOW);
                setActionLabels(L"View Logs", L"DB Health", L"", L"", L"", L"");
                std::ostringstream os;
                os << GEO_APP_NAME << " " << GEO_APP_VERSION << "\r\n"
                   << GEO_APP_EDITION << "\r\n"
                   << "Developer: " << GEO_APP_DEVELOPER << "\r\n"
                   << "Architecture: Native Win32 C++17 / SQLite (Local-First, Offline)\r\n\r\n"
                   << "Privacy Commitment:\r\n"
                   << "- No hidden telemetry or unauthorized network transmission.\r\n"
                   << "- No keylogging, clipboard snooping, or covert screenshots.\r\n"
                   << "- All monitoring modules are disabled by default and require explicit consent.\r\n"
                   << "- Data stays locally on your computer under %LOCALAPPDATA%\\GeoTimeTracker\\ (or portable folder).\r\n\r\n"
                   << "Global Hotkeys:\r\n"
                   << "  Ctrl+Alt+S  Start / Stop tracking\r\n"
                   << "  Ctrl+Alt+P  Pause / Resume tracking\r\n"
                   << "  Ctrl+Alt+Q  Quick Tracking Launcher\r\n"
                   << "  Ctrl+Alt+G  Show / Hide dashboard\r\n";
                setText(txtPanel, os.str());
                break;
            }
        }
    }

    void handlePageAction(int slot) {
        I selId = selectedListId();
        I empId = selectedComboId(cmbEmp, empIds);
        I now = utcSeconds();
        std::tm lt = toLocalTm(now); lt.tm_hour = 0; lt.tm_min = 0; lt.tm_sec = 0;
        I monthStart = fromLocalTm(lt) - static_cast<I>(lt.tm_mday - 1) * 86400;

        if (activePage == geo_ids::NAV_DASHBOARD) {
            if (slot == 1) { app->attendance().clockIn(empId); MessageBoxW(hwnd, L"Clocked in.", L"Attendance", MB_OK); }
            else if (slot == 2) { app->attendance().clockOut(empId); MessageBoxW(hwnd, L"Clocked out.", L"Attendance", MB_OK); }
            else if (slot == 3) {
                S eod = app->reports().generateEndOfDaySummary(empId, now);
                MessageBoxW(hwnd, toWide(eod).c_str(), L"End-of-Day Summary", MB_OK);
            } else if (slot == 4) {
                quickLauncher();
            } else if (slot == 5) {
                auto alerts = app->projects().checkBudgetAlerts();
                S msg;
                for (const auto& a : alerts) msg += "- " + a + "\r\n";
                if (msg.empty()) msg = "All active projects are within their estimated hour budgets.";
                MessageBoxW(hwnd, toWide(msg).c_str(), L"Project Budget Alerts", MB_OK);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_TRACKER) {
            if (slot == 1) {
                S name;
                if (promptTextDialog(L"Save Session Template", L"Template name:", "", name) && !trim(name).empty()) {
                    SessionTemplate t;
                    t.name = name;
                    t.employeeId = empId;
                    t.projectId = selectedComboId(cmbProj, projIds);
                    t.taskId = selectedComboId(cmbTask, taskIds);
                    t.billable = SendMessageW(chkBillable, BM_GETCHECK, 0, 0) == BST_CHECKED;
                    t.notes = getText(editNotes);
                    t.tags = getText(editTags);
                    app->sessions().saveTemplate(t);
                    MessageBoxW(hwnd, L"Template saved.", L"Templates", MB_OK);
                }
            } else if (slot == 2) {
                auto tmpls = app->sessions().listTemplates();
                if (tmpls.empty()) { MessageBoxW(hwnd, L"No templates saved yet.", L"Templates", MB_OK); return; }
                const auto& t = tmpls[0];
                setText(editNotes, t.notes);
                setText(editTags, t.tags);
                SendMessageW(chkBillable, BM_SETCHECK, t.billable ? BST_CHECKED : BST_UNCHECKED, 0);
                MessageBoxW(hwnd, toWide("Applied template: " + t.name).c_str(), L"Templates", MB_OK);
            } else if (slot == 3) {
                S p = saveFileDialog(L"CSV Files\0*.csv\0All Files\0*.*\0", L"csv", L"sessions.csv");
                if (!p.empty() && app->reports().exportSessionsCsv(SessionFilter{}, p))
                    MessageBoxW(hwnd, L"CSV exported.", L"Export", MB_OK);
            } else if (slot == 4) {
                S p = saveFileDialog(L"JSON Files\0*.json\0All Files\0*.*\0", L"json", L"sessions.json");
                if (!p.empty() && app->reports().exportSessionsJson(SessionFilter{}, p))
                    MessageBoxW(hwnd, L"JSON exported.", L"Export", MB_OK);
            } else if (slot == 5) {
                quickLauncher();
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_TIMESHEETS) {
            if (slot == 1) {
                S mins;
                if (promptTextDialog(L"Manual Time Entry", L"Duration in minutes (ending now):", "60", mins)) {
                    I sec = parseLongSafe(mins, 0) * 60;
                    if (sec <= 0) throw std::runtime_error("Duration must be positive.");
                    WorkSession ws;
                    ws.employeeId = empId;
                    ws.projectId = selectedComboId(cmbProj, projIds);
                    ws.taskId = selectedComboId(cmbTask, taskIds);
                    ws.endedUtc = utcSeconds();
                    ws.startedUtc = ws.endedUtc - sec;
                    ws.seconds = sec;
                    ws.paidSeconds = sec;
                    ws.billable = SendMessageW(chkBillable, BM_GETCHECK, 0, 0) == BST_CHECKED;
                    ws.rateMinor = empId > 0 ? app->employees().getById(empId).rateMinor : 0;
                    ws.currency = empId > 0 ? app->employees().getById(empId).currency : "USD";
                    ws.notes = getText(editNotes);
                    ws.isManual = true;
                    app->sessions().createManualSession(ws);
                }
            } else if (slot == 2 && selId > 0) {
                WorkSession ws = app->sessions().getById(selId);
                I mid = ws.startedUtc + (ws.endedUtc - ws.startedUtc) / 2;
                app->sessions().splitSession(selId, mid);
                MessageBoxW(hwnd, L"Session split at midpoint with audit log.", L"Split", MB_OK);
            } else if (slot == 3 && selId > 0) {
                int idx = ListView_GetNextItem(listView, -1, LVNI_SELECTED);
                if (idx >= 0 && static_cast<size_t>(idx + 1) < currentRowIds.size()) {
                    app->sessions().mergeSessions(currentRowIds[idx], currentRowIds[idx + 1]);
                    MessageBoxW(hwnd, L"Sessions merged with audit log.", L"Merge", MB_OK);
                }
            } else if (slot == 4 && selId > 0) {
                app->sessions().setApprovalStatus(selId, "approved", "Approved locally");
            } else if (slot == 5) {
                S p = openFileDialog(L"CSV Files\0*.csv\0All Files\0*.*\0");
                if (!p.empty()) {
                    auto preview = app->sessions().previewCsvImport(p);
                    int valid = 0, dup = 0;
                    for (const auto& r : preview) { if (r.valid && !r.duplicate) valid++; else if (r.duplicate) dup++; }
                    S prompt = "Found " + std::to_string(valid) + " valid row(s), " +
                               std::to_string(dup) + " duplicate/overlapping row(s). Import valid rows?";
                    if (valid > 0 && MessageBoxW(hwnd, toWide(prompt).c_str(), L"CSV Import Preview", MB_YESNO) == IDYES) {
                        int imported = app->sessions().commitCsvImport(preview, empId);
                        MessageBoxW(hwnd, toWide("Imported " + std::to_string(imported) + " sessions.").c_str(), L"Import", MB_OK);
                    }
                }
            } else if (slot == 6) {
                S p = saveFileDialog(L"HTML Files\0*.html\0All Files\0*.*\0", L"html", L"timesheet.html");
                if (!p.empty() && app->reports().exportSessionsHtml(SessionFilter{}, p))
                    MessageBoxW(hwnd, L"Printable HTML timesheet saved.", L"Export", MB_OK);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_EMPLOYEES) {
            if (slot == 1) {
                S name;
                if (promptTextDialog(L"Add Employee", L"Full name:", "", name) && !trim(name).empty()) {
                    Employee e; e.fullName = name; e.rateMinor = 1000; e.currency = "USD";
                    app->employees().create(e);
                    reloadCombos();
                }
            } else if (slot == 2 && selId > 0) {
                Employee e = app->employees().getById(selId);
                S rateStr;
                if (promptTextDialog(L"Update Hourly Rate", L"Rate in minor units (e.g. 1500 = 15.00):", std::to_string(e.rateMinor), rateStr)) {
                    e.rateMinor = std::max<I>(0, parseLongSafe(rateStr, e.rateMinor));
                    app->employees().update(e);
                }
            } else if (slot == 3 && selId > 0) {
                Employee e = app->employees().getById(selId);
                app->employees().setArchived(selId, !e.archived);
                reloadCombos();
            } else if (slot == 4 && selId > 0) {
                if (MessageBoxW(hwnd, L"Delete this employee? (Blocked if historical sessions exist)", L"Confirm", MB_YESNO) == IDYES) {
                    if (!app->employees().remove(selId))
                        MessageBoxW(hwnd, L"Cannot delete: historical sessions reference this employee. Use Archive instead.", L"Protected", MB_ICONWARNING);
                    reloadCombos();
                }
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_CLIENTS) {
            if (slot == 1) {
                S name;
                if (promptTextDialog(L"Add Client", L"Company name:", "", name) && !trim(name).empty()) {
                    Client c; c.companyName = name;
                    app->clients().create(c);
                }
            } else if (slot == 2 && selId > 0) {
                Client c = app->clients().getById(selId);
                S name;
                if (promptTextDialog(L"Rename Client", L"Company name:", c.companyName, name)) {
                    c.companyName = name;
                    app->clients().update(c);
                }
            } else if (slot == 3 && selId > 0) {
                Client c = app->clients().getById(selId);
                app->clients().setArchived(selId, !c.archived);
            } else if (slot == 4 && selId > 0) {
                if (!app->clients().remove(selId))
                    MessageBoxW(hwnd, L"Cannot delete: projects or invoices reference this client. Use Archive instead.", L"Protected", MB_ICONWARNING);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_PROJECTS) {
            if (slot == 1) {
                S name;
                if (promptTextDialog(L"Add Project", L"Project name:", "", name) && !trim(name).empty()) {
                    Project p; p.name = name;
                    app->projects().create(p);
                    reloadCombos();
                }
            } else if (slot == 2 && selId > 0) {
                Project p = app->projects().getById(selId);
                app->projects().setFavorite(selId, !p.favorite);
                reloadCombos();
            } else if (slot == 3 && selId > 0) {
                Project p = app->projects().getById(selId);
                app->projects().setArchived(selId, !p.archived);
                reloadCombos();
            } else if (slot == 4 && selId > 0) {
                if (!app->projects().remove(selId))
                    MessageBoxW(hwnd, L"Cannot delete: historical sessions reference this project. Use Archive instead.", L"Protected", MB_ICONWARNING);
                reloadCombos();
            } else if (slot == 5) {
                auto alerts = app->projects().checkBudgetAlerts();
                S msg;
                for (const auto& a : alerts) msg += "- " + a + "\r\n";
                if (msg.empty()) msg = "No project budget alerts.";
                MessageBoxW(hwnd, toWide(msg).c_str(), L"Budget Alerts", MB_OK);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_TASKS) {
            if (slot == 1) {
                S name;
                if (promptTextDialog(L"Add Task", L"Task name:", "", name) && !trim(name).empty()) {
                    Task t; t.name = name; t.projectId = selectedComboId(cmbProj, projIds);
                    app->tasks().create(t);
                    reloadCombos();
                }
            } else if (slot == 2 && selId > 0) {
                Task t = app->tasks().getById(selId);
                app->tasks().setCompleted(selId, !t.completed);
            } else if (slot == 3 && selId > 0) {
                Task t = app->tasks().getById(selId);
                app->tasks().setFavorite(selId, !t.favorite);
                reloadCombos();
            } else if (slot == 4 && selId > 0) {
                Task t = app->tasks().getById(selId);
                app->tasks().setArchived(selId, !t.archived);
                reloadCombos();
            } else if (slot == 5 && selId > 0) {
                if (!app->tasks().remove(selId))
                    MessageBoxW(hwnd, L"Cannot delete: historical sessions reference this task. Use Archive instead.", L"Protected", MB_ICONWARNING);
                reloadCombos();
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_ACTIVITY) {
            if (slot == 1) {
                if (!app->activity().isConsented()) {
                    if (MessageBoxW(hwnd,
                        L"Application activity monitoring records ONLY the foreground executable name "
                        L"and duration during active work sessions.\n\nNo keystrokes, passwords, clipboard contents, "
                        L"or window contents are ever collected.\n\nDo you explicitly consent to enable this?",
                        L"Explicit Consent Required", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        app->activity().setConsent(true);
                        app->activity().setEnabled(true);
                    }
                } else {
                    bool next = !app->activity().isEnabled();
                    app->activity().setEnabled(next);
                }
            } else if (slot == 2) {
                S exe;
                if (promptTextDialog(L"Exclude Application", L"Executable name (e.g. keepass.exe):", "", exe))
                    app->activity().addExclusion(exe);
            } else if (slot == 3) {
                MessageBoxW(hwnd, toWide(app->reports().generateActivityText(monthStart, now + 86400)).c_str(),
                            L"Activity Summary", MB_OK);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_SCREENSHOTS) {
            if (slot == 1) {
                if (!app->screenshots().isConsented()) {
                    if (MessageBoxW(hwnd,
                        L"Screenshot monitoring captures periodic screenshots ONLY while tracking is active "
                        L"(paused during breaks/idle/stopped). Files stay strictly local on your computer.\n\n"
                        L"Do you explicitly consent to enable screenshot capture?",
                        L"Explicit Consent Required", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        app->screenshots().setConsent(true);
                        app->screenshots().setEnabled(true);
                    }
                } else {
                    app->screenshots().setEnabled(!app->screenshots().isEnabled());
                }
            } else if (slot == 2) {
                S path;
                if (app->screenshots().captureNow(app->activeSessionId(), empId, selectedComboId(cmbProj, projIds), &path))
                    MessageBoxW(hwnd, toWide("Captured: " + path).c_str(), L"Screenshot", MB_OK);
                else
                    MessageBoxW(hwnd, L"Screenshot disabled (consent required) or capture unavailable.", L"Screenshot", MB_ICONINFORMATION);
            } else if (slot == 3 && selId > 0) {
                if (MessageBoxW(hwnd, L"Delete selected screenshot permanently?", L"Confirm", MB_YESNO) == IDYES)
                    app->screenshots().deleteScreenshot(selId);
            } else if (slot == 4) {
                int removed = app->screenshots().enforceRetention();
                MessageBoxW(hwnd, toWide("Cleaned up " + std::to_string(removed) + " screenshot(s).").c_str(), L"Retention", MB_OK);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_EARNINGS) {
            if (slot == 1) {
                S rate;
                if (promptTextDialog(L"Manual FX Rate (USD -> PHP)", L"Enter manual exchange rate (not live market):", "56.0", rate))
                    app->earnings().setExchangeRate("USD", "PHP", parseDoubleSafe(rate, 56.0));
            } else if (slot == 2) {
                PayrollPeriod p;
                p.name = "Period " + formatDateLocal(now);
                p.startDate = formatDateLocal(monthStart);
                p.endDate = formatDateLocal(now);
                app->earnings().createPayrollPeriod(p);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_ATTENDANCE) {
            if (slot == 1) app->attendance().clockIn(empId);
            else if (slot == 2) app->attendance().clockOut(empId);
            else if (slot == 3) {
                S hdate;
                if (promptTextDialog(L"Add Holiday", L"Date (YYYY-MM-DD):", formatDateLocal(now), hdate)) {
                    HolidayRecord h; h.holidayDate = hdate; h.name = "Holiday";
                    app->attendance().addHoliday(h);
                }
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_REPORTS) {
            SessionFilter f;
            if (slot == 1) {
                S p = saveFileDialog(L"CSV Files\0*.csv\0", L"csv", L"report.csv");
                if (!p.empty()) app->reports().exportSessionsCsv(f, p);
            } else if (slot == 2) {
                S p = saveFileDialog(L"JSON Files\0*.json\0", L"json", L"report.json");
                if (!p.empty()) app->reports().exportSessionsJson(f, p);
            } else if (slot == 3) {
                S p = saveFileDialog(L"Text Files\0*.txt\0", L"txt", L"report.txt");
                if (!p.empty()) app->reports().exportSessionsTxt(f, p);
            } else if (slot == 4) {
                S p = saveFileDialog(L"HTML Files\0*.html\0", L"html", L"report.html");
                if (!p.empty()) app->reports().exportSessionsHtml(f, p);
            } else if (slot == 5) {
                fs::path tmp = fs::path(app->dataRoot()) / "exports" / "print_report.html";
                if (app->reports().exportSessionsHtml(f, tmp.string())) {
                    ShellExecuteW(hwnd, L"open", toWide(tmp.string()).c_str(), nullptr, nullptr, SW_SHOW);
                }
            } else if (slot == 6) {
                MessageBoxW(hwnd, toWide(app->reports().generateEndOfDaySummary(empId, now)).c_str(),
                            L"End-of-Day Summary", MB_OK);
            }
            return;
        }

        if (activePage == geo_ids::NAV_INVOICES) {
            if (slot == 1) {
                SessionFilter f; f.billableFilter = 1; f.limit = 100;
                std::vector<I> sids;
                for (const auto& s : app->sessions().list(f)) {
                    if (s.endedUtc > 0) sids.push_back(s.id);
                }
                if (sids.empty()) {
                    MessageBoxW(hwnd, L"No completed billable sessions available to invoice.", L"Invoices", MB_OK);
                } else {
                    I cid = 0;
                    auto cs = app->clients().list();
                    if (!cs.empty()) cid = cs[0].id;
                    S num = app->invoices().generateNextInvoiceNumber(app->settings().get("invoice_prefix", "INV-"));
                    app->invoices().createFromSessions(cid, empId, sids, num,
                        formatDateLocal(now), formatDateLocal(now + 14 * 86400),
                        app->settings().get("default_currency", "USD"));
                    MessageBoxW(hwnd, toWide("Created invoice " + num).c_str(), L"Invoices", MB_OK);
                }
            } else if (slot == 2 && selId > 0) {
                S amt;
                if (promptTextDialog(L"Record Payment", L"Amount in minor units (e.g. 5000 = 50.00):", "", amt)) {
                    app->invoices().addPayment(selId, parseLongSafe(amt, 0), "Bank Transfer");
                }
            } else if (slot == 3 && selId > 0) {
                S p = saveFileDialog(L"HTML Files\0*.html\0", L"html", L"invoice.html");
                if (!p.empty()) {
                    std::ofstream f(p, std::ios::binary);
                    f << app->invoices().renderPrintableHtml(selId);
                    f.close();
                    MessageBoxW(hwnd, L"Invoice HTML exported.", L"Invoices", MB_OK);
                }
            } else if (slot == 4 && selId > 0) {
                fs::path tmp = fs::path(app->dataRoot()) / "exports" / ("invoice_" + std::to_string(selId) + ".html");
                std::ofstream f(tmp, std::ios::binary);
                f << app->invoices().renderPrintableHtml(selId);
                f.close();
                ShellExecuteW(hwnd, L"open", toWide(tmp.string()).c_str(), nullptr, nullptr, SW_SHOW);
            } else if (slot == 5 && selId > 0) {
                if (MessageBoxW(hwnd, L"Delete selected invoice?", L"Confirm", MB_YESNO) == IDYES)
                    app->invoices().deleteInvoice(selId);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_BACKUP) {
            if (slot == 1) {
                BackupRecord b = app->backups().createBackup("manual");
                MessageBoxW(hwnd, toWide("Backup verified & saved:\n" + b.filePath).c_str(), L"Backup", MB_OK);
            } else if (slot == 2) {
                S p = openFileDialog(L"SQLite Backup\0*.db\0All Files\0*.*\0");
                if (!p.empty() && MessageBoxW(hwnd,
                    L"Restore database from backup? A pre-restore safety backup will be created first.",
                    L"Confirm Restore", MB_YESNO | MB_ICONWARNING) == IDYES) {
                    S safety, err;
                    if (app->backups().restoreBackup(p, &safety, &err))
                        MessageBoxW(hwnd, toWide("Restored! Safety backup: " + safety).c_str(), L"Restore Complete", MB_OK);
                    else
                        MessageBoxW(hwnd, toWide("Restore failed: " + err).c_str(), L"Restore Error", MB_ICONERROR);
                }
            } else if (slot == 3) {
                S p = saveFileDialog(L"JSON Files\0*.json\0", L"json", L"geo_data_export.json");
                if (!p.empty() && app->backups().exportAllDataJson(p))
                    MessageBoxW(hwnd, L"Full JSON backup exported.", L"Export", MB_OK);
            } else if (slot == 4) {
                DatabaseHealth h = inspectDatabaseHealth(app->db());
                MessageBoxW(hwnd, toWide("Integrity: " + h.integrityStatus + "\nSchema v" + std::to_string(h.schemaVersion)).c_str(),
                            L"Database Health", MB_OK);
            } else if (slot == 5) {
                int r1 = app->backups().enforceRetention(static_cast<int>(app->settings().getInt("backup_keep_count", 14)), 90);
                int r2 = app->diagnostics().enforceLogRetention(30);
                MessageBoxW(hwnd, toWide("Removed " + std::to_string(r1) + " old backup(s) and " + std::to_string(r2) + " old log(s).").c_str(),
                            L"Storage Cleanup", MB_OK);
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_SETTINGS) {
            if (slot == 1) {
                darkTheme = !darkTheme;
                app->settings().set("theme", darkTheme ? "dark" : "light");
                applyThemeBrushes();
                InvalidateRect(hwnd, nullptr, TRUE);
            } else if (slot == 2) {
                wchar_t exeBuf[MAX_PATH]{};
                GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
                bool next = !SettingsManager::isWindowsAutoStartEnabled();
                SettingsManager::setWindowsAutoStart(next, toUtf8(exeBuf));
                app->settings().setBool("windows_autostart", next);
            } else if (slot == 3) {
                S p = saveFileDialog(L"JSON Files\0*.json\0", L"json", L"settings.json");
                if (!p.empty()) app->settings().exportJson(p);
            } else if (slot == 4) {
                S p = openFileDialog(L"JSON Files\0*.json\0");
                if (!p.empty()) app->settings().importJson(p);
            } else if (slot == 5) {
                MessageBoxW(hwnd, toWide(app->diagnostics().readRecentLogs(80)).c_str(), L"Diagnostic Logs", MB_OK);
            } else if (slot == 6) {
                if (MessageBoxW(hwnd, L"Revoke all monitoring consent and disable activity/screenshot monitoring?",
                                L"Privacy Reset", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                    app->activity().setConsent(false);
                    app->screenshots().setConsent(false);
                }
            }
            refreshCurrentPage();
            return;
        }

        if (activePage == geo_ids::NAV_ABOUT) {
            if (slot == 1) MessageBoxW(hwnd, toWide(app->diagnostics().readRecentLogs(80)).c_str(), L"Diagnostic Logs", MB_OK);
            else if (slot == 2) {
                DatabaseHealth h = inspectDatabaseHealth(app->db());
                MessageBoxW(hwnd, toWide("Integrity: " + h.integrityStatus + "\nSchema v" + std::to_string(h.schemaVersion)).c_str(),
                            L"Database Health", MB_OK);
            }
        }
    }

    void quickLauncher() {
        auto rec = app->projects().listRecent(10);
        if (rec.empty()) {
            MessageBoxW(hwnd, L"Create a project first to use the Quick Tracking Launcher.", L"Quick Launch", MB_OK);
            return;
        }
        S choice = rec[0].name;
        if (promptTextDialog(L"Quick Tracking Launcher", L"Start tracking project name:", choice, choice)) {
            I pid = 0;
            for (const auto& p : app->projects().list("", false)) {
                if (toLower(p.name) == toLower(trim(choice))) { pid = p.id; break; }
            }
            if (pid > 0 && app->activeSessionId() == 0) {
                app->startTracking(selectedComboId(cmbEmp, empIds), pid, 0, true, "Quick launch", "quick");
                refreshLiveSummary();
                refreshCurrentPage();
            }
        }
    }

    void layoutControls(int w, int h) {
        int sbW = 175;
        int contentX = sbW + 16;
        int contentW = std::max(300, w - contentX - 16);

        for (int i = 0; i < geo_ids::NAV_COUNT; ++i) {
            MoveWindow(navBtns[i], 8, 12 + i * 34, sbW - 16, 30, TRUE);
        }
        MoveWindow(lblHeader, contentX, 12, contentW - 220, 26, TRUE);
        MoveWindow(btnTheme, contentX + contentW - 210, 10, 96, 26, TRUE);
        MoveWindow(btnFloat, contentX + contentW - 106, 10, 106, 26, TRUE);
        MoveWindow(lblClock, contentX, 38, contentW, 20, TRUE);
        MoveWindow(lblTimer, contentX, 60, 220, 42, TRUE);
        MoveWindow(lblStatus, contentX + 224, 72, contentW - 224, 24, TRUE);

        // Quick selector row
        int selW = std::max(100, (contentW - 24) / 3);
        MoveWindow(cmbEmp, contentX, 108, selW, 220, TRUE);
        MoveWindow(cmbProj, contentX + selW + 12, 108, selW, 220, TRUE);
        MoveWindow(cmbTask, contentX + (selW + 12) * 2, 108, selW, 220, TRUE);

        // Notes / Tags / Billable row
        MoveWindow(editNotes, contentX, 138, contentW - 270, 24, TRUE);
        MoveWindow(editTags, contentX + contentW - 262, 138, 160, 24, TRUE);
        MoveWindow(chkBillable, contentX + contentW - 94, 140, 94, 22, TRUE);

        // Tracking control buttons row
        MoveWindow(btnStart, contentX, 168, 86, 28, TRUE);
        MoveWindow(btnPause, contentX + 92, 168, 76, 28, TRUE);
        MoveWindow(btnResume, contentX + 174, 168, 80, 28, TRUE);
        MoveWindow(btnPaidBrk, contentX + 260, 168, 90, 28, TRUE);
        MoveWindow(btnUnpaidBrk, contentX + 356, 168, 102, 28, TRUE);
        MoveWindow(btnStop, contentX + 464, 168, 76, 28, TRUE);
        MoveWindow(btnPomo, contentX + 546, 168, 92, 28, TRUE);
        MoveWindow(btnQuick, contentX + 644, 168, 96, 28, TRUE);

        // Page action bar & search
        MoveWindow(btnAction1, contentX, 206, 110, 26, TRUE);
        MoveWindow(btnAction2, contentX + 114, 206, 104, 26, TRUE);
        MoveWindow(btnAction3, contentX + 222, 206, 98, 26, TRUE);
        MoveWindow(btnAction4, contentX + 324, 206, 98, 26, TRUE);
        MoveWindow(btnAction5, contentX + 426, 206, 98, 26, TRUE);
        MoveWindow(btnAction6, contentX + 528, 206, 92, 26, TRUE);
        MoveWindow(editSearch, contentX + contentW - 180, 206, 180, 26, TRUE);

        int bodyH = std::max(120, h - 246 - 12);
        MoveWindow(listView, contentX, 244, contentW, bodyH, TRUE);
        MoveWindow(txtPanel, contentX, 244, contentW, bodyH, TRUE);
    }
};

static MainUiState* g_ui = nullptr;

static HWND mkCtrl(HWND parent, const wchar_t* cls, const wchar_t* txt, DWORD style,
                   int id, HFONT font, DWORD exStyle = 0) {
    HWND h = CreateWindowExW(exStyle, cls, txt, WS_CHILD | WS_VISIBLE | style,
                             0, 0, 10, 10, parent, (HMENU)(INT_PTR)id,
                             GetModuleHandleW(nullptr), nullptr);
    if (font) SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
    return h;
}

static LRESULT CALLBACK mainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    MainUiState* ui = g_ui;
    try {
        switch (msg) {
            case WM_CREATE: {
                ui->hwnd = hwnd;
                ui->fontUi = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                ui->fontBold = CreateFontW(-15, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                ui->fontTimer = CreateFontW(-32, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
                ui->darkTheme = (ui->app->settings().get("theme", "light") == "dark");
                ui->applyThemeBrushes();

                for (int i = 0; i < geo_ids::NAV_COUNT; ++i) {
                    ui->navBtns[i] = mkCtrl(hwnd, L"BUTTON", kNavNames[i], BS_PUSHBUTTON,
                                            geo_ids::IDC_NAV_BASE + i, ui->fontUi);
                }
                ui->lblHeader = mkCtrl(hwnd, L"STATIC", L"Dashboard", 0, 0, ui->fontBold);
                ui->lblClock = mkCtrl(hwnd, L"STATIC", L"", 0, 0, ui->fontUi);
                ui->lblTimer = mkCtrl(hwnd, L"STATIC", L"00:00:00", 0, 0, ui->fontTimer);
                ui->lblStatus = mkCtrl(hwnd, L"STATIC", L"Status: Stopped", 0, 0, ui->fontUi);

                ui->cmbEmp = mkCtrl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, geo_ids::IDC_CMB_EMPLOYEE, ui->fontUi);
                ui->cmbProj = mkCtrl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, geo_ids::IDC_CMB_PROJECT, ui->fontUi);
                ui->cmbTask = mkCtrl(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, geo_ids::IDC_CMB_TASK, ui->fontUi);

                ui->editNotes = mkCtrl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, geo_ids::IDC_EDIT_NOTES, ui->fontUi, WS_EX_CLIENTEDGE);
                SendMessageW(ui->editNotes, 0x1501 /*EM_SETCUEBANNER*/, TRUE, (LPARAM)L"Session notes...");
                ui->editTags = mkCtrl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, geo_ids::IDC_EDIT_TAGS, ui->fontUi, WS_EX_CLIENTEDGE);
                SendMessageW(ui->editTags, 0x1501, TRUE, (LPARAM)L"tags (comma-sep)");
                ui->chkBillable = mkCtrl(hwnd, L"BUTTON", L"Billable", BS_AUTOCHECKBOX, geo_ids::IDC_CHK_BILLABLE, ui->fontUi);
                SendMessageW(ui->chkBillable, BM_SETCHECK, BST_CHECKED, 0);

                ui->btnStart = mkCtrl(hwnd, L"BUTTON", L"Start", BS_PUSHBUTTON, geo_ids::IDC_BTN_START, ui->fontUi);
                ui->btnPause = mkCtrl(hwnd, L"BUTTON", L"Pause", BS_PUSHBUTTON, geo_ids::IDC_BTN_PAUSE, ui->fontUi);
                ui->btnResume = mkCtrl(hwnd, L"BUTTON", L"Resume", BS_PUSHBUTTON, geo_ids::IDC_BTN_RESUME, ui->fontUi);
                ui->btnPaidBrk = mkCtrl(hwnd, L"BUTTON", L"Paid Break", BS_PUSHBUTTON, geo_ids::IDC_BTN_PAID_BREAK, ui->fontUi);
                ui->btnUnpaidBrk = mkCtrl(hwnd, L"BUTTON", L"Unpaid Break", BS_PUSHBUTTON, geo_ids::IDC_BTN_UNPAID_BRK, ui->fontUi);
                ui->btnStop = mkCtrl(hwnd, L"BUTTON", L"Stop", BS_PUSHBUTTON, geo_ids::IDC_BTN_STOP, ui->fontUi);
                ui->btnPomo = mkCtrl(hwnd, L"BUTTON", L"Pomodoro", BS_PUSHBUTTON, geo_ids::IDC_BTN_POMODORO, ui->fontUi);
                ui->btnQuick = mkCtrl(hwnd, L"BUTTON", L"Quick Launch", BS_PUSHBUTTON, geo_ids::IDC_BTN_QUICK_LAUNCH, ui->fontUi);
                ui->btnTheme = mkCtrl(hwnd, L"BUTTON", L"Theme", BS_PUSHBUTTON, geo_ids::IDC_BTN_THEME, ui->fontUi);
                ui->btnFloat = mkCtrl(hwnd, L"BUTTON", L"Floating Timer", BS_PUSHBUTTON, geo_ids::IDC_BTN_FLOATING, ui->fontUi);

                ui->btnAction1 = mkCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, geo_ids::IDC_BTN_ADD, ui->fontUi);
                ui->btnAction2 = mkCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, geo_ids::IDC_BTN_EDIT, ui->fontUi);
                ui->btnAction3 = mkCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, geo_ids::IDC_BTN_DELETE, ui->fontUi);
                ui->btnAction4 = mkCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, geo_ids::IDC_BTN_ARCHIVE, ui->fontUi);
                ui->btnAction5 = mkCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, geo_ids::IDC_BTN_REFRESH, ui->fontUi);
                ui->btnAction6 = mkCtrl(hwnd, L"BUTTON", L"", BS_PUSHBUTTON, geo_ids::IDC_BTN_EXPORT_CSV, ui->fontUi);

                ui->editSearch = mkCtrl(hwnd, L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, geo_ids::IDC_EDIT_SEARCH, ui->fontUi, WS_EX_CLIENTEDGE);
                SendMessageW(ui->editSearch, 0x1501, TRUE, (LPARAM)L"Search...");

                ui->listView = mkCtrl(hwnd, WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_BORDER,
                                      geo_ids::IDC_LIST_MAIN, ui->fontUi);
                ListView_SetExtendedListViewStyle(ui->listView, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
                ui->txtPanel = mkCtrl(hwnd, L"EDIT", L"", WS_BORDER | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
                                      0, ui->fontUi);

                HICON hIcon = LoadIconW(ui->inst, MAKEINTRESOURCEW(geo_ids::IDI_APP_ICON));
                ui->tray.install(hwnd, hIcon, L"Geo Time Tracker 1.1.0");
                ui->floating.create(ui->inst, hwnd);
                ui->floating.restorePosition(ui->app->settings());
                if (ui->app->settings().getBool("floating_visible", false)) ui->floating.show(true);

                // Global hotkeys (conflict-safe: silent failure logged if OS/another app claims hotkey)
                if (!RegisterHotKey(hwnd, geo_ids::HK_START_STOP, MOD_CONTROL | MOD_ALT, 'S'))
                    ui->app->diagnostics().warn("Hotkey", "Ctrl+Alt+S unavailable (conflict with another app).");
                if (!RegisterHotKey(hwnd, geo_ids::HK_PAUSE_RESUME, MOD_CONTROL | MOD_ALT, 'P'))
                    ui->app->diagnostics().warn("Hotkey", "Ctrl+Alt+P unavailable.");
                if (!RegisterHotKey(hwnd, geo_ids::HK_QUICK_LAUNCH, MOD_CONTROL | MOD_ALT, 'Q'))
                    ui->app->diagnostics().warn("Hotkey", "Ctrl+Alt+Q unavailable.");
                if (!RegisterHotKey(hwnd, geo_ids::HK_SHOW_HIDE, MOD_CONTROL | MOD_ALT, 'G'))
                    ui->app->diagnostics().warn("Hotkey", "Ctrl+Alt+G unavailable.");

                ui->reloadCombos();
                ui->app->recoverOrphansIfAny(hwnd);
                ui->refreshCurrentPage();
                ui->refreshLiveSummary();

                // Periodic timers (separate UI tick from DB checkpoint to keep UI responsive!)
                SetTimer(hwnd, geo_ids::TMR_UI_TICK, 500, nullptr);
                SetTimer(hwnd, geo_ids::TMR_CHECKPOINT, 15000, nullptr);
                SetTimer(hwnd, geo_ids::TMR_IDLE_POLL, 5000, nullptr);
                SetTimer(hwnd, geo_ids::TMR_ACTIVITY_POLL, 15000, nullptr);
                SetTimer(hwnd, geo_ids::TMR_AUTO_BACKUP, 60000, nullptr);
                return 0;
            }
            case WM_SIZE:
                if (ui) ui->layoutControls(LOWORD(lParam), HIWORD(lParam));
                return 0;

            case WM_CTLCOLORSTATIC: {
                if (ui && ui->darkTheme) {
                    HDC hdc = (HDC)wParam;
                    SetTextColor(hdc, RGB(243, 244, 246));
                    SetBkColor(hdc, RGB(31, 41, 55));
                    return (LRESULT)ui->brContent;
                }
                break;
            }

            case WM_ERASEBKGND: {
                if (ui && ui->brContent && ui->brSidebar) {
                    HDC hdc = (HDC)wParam;
                    RECT rc{};
                    GetClientRect(hwnd, &rc);
                    RECT sb = rc; sb.right = 175;
                    RECT ct = rc; ct.left = 175;
                    FillRect(hdc, &sb, ui->brSidebar);
                    FillRect(hdc, &ct, ui->brContent);
                    return 1;
                }
                break;
            }

            case WM_POWERBROADCAST:
                if (wParam == PBT_APMSUSPEND && ui && ui->app->activeSessionId() > 0) {
                    ui->app->checkpointActiveSession();
                    ui->app->diagnostics().info("Power", "System suspending — checkpoint persisted.");
                } else if (wParam == PBT_APMRESUMEAUTOMATIC && ui) {
                    ui->app->timer().checkClockAndSleepAnomaly(10000);
                    ui->app->diagnostics().info("Power", "System resumed.");
                }
                return TRUE;

            case WM_TIMECHANGE:
                if (ui) {
                    ui->app->timer().checkClockAndSleepAnomaly(5000);
                    ui->app->diagnostics().warn("Clock", "System clock change detected.");
                }
                return 0;

            case WM_HOTKEY: {
                if (!ui) return 0;
                if (wParam == geo_ids::HK_START_STOP) {
                    if (ui->app->activeSessionId() > 0) ui->app->stopTracking();
                    else ui->app->startTracking(ui->selectedComboId(ui->cmbEmp, ui->empIds),
                                                ui->selectedComboId(ui->cmbProj, ui->projIds),
                                                ui->selectedComboId(ui->cmbTask, ui->taskIds),
                                                SendMessageW(ui->chkBillable, BM_GETCHECK, 0, 0) == BST_CHECKED,
                                                ui->getText(ui->editNotes), ui->getText(ui->editTags));
                    ui->refreshLiveSummary();
                    ui->refreshCurrentPage();
                } else if (wParam == geo_ids::HK_PAUSE_RESUME && ui->app->activeSessionId() > 0) {
                    if (ui->app->timer().state == Timer::Paused) ui->app->resumeTracking();
                    else ui->app->pauseTracking();
                    ui->refreshLiveSummary();
                } else if (wParam == geo_ids::HK_QUICK_LAUNCH) {
                    ui->quickLauncher();
                } else if (wParam == geo_ids::HK_SHOW_HIDE) {
                    if (IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE);
                    else { ShowWindow(hwnd, SW_RESTORE); SetForegroundWindow(hwnd); }
                }
                return 0;
            }

            case WM_TIMER: {
                if (!ui) return 0;
                if (wParam == geo_ids::TMR_UI_TICK) {
                    if (ui->app->pomodoro().tick()) {
                        bool wasFocus = (ui->app->pomodoro().phase == PomodoroTimer::Focus);
                        ui->app->notifications().notify("pomodoro", "Pomodoro Complete",
                            wasFocus ? "Focus interval completed. Time for a break!" : "Break completed!");
                        ui->tray.showBalloon(L"Pomodoro Complete",
                            wasFocus ? L"Focus interval finished!" : L"Break finished!");
                        if (wasFocus) ui->app->pomodoro().startBreak();
                        else ui->app->pomodoro().stop();
                    }
                    ui->refreshLiveSummary();
                } else if (wParam == geo_ids::TMR_CHECKPOINT) {
                    if (ui->app->activeSessionId() > 0) {
                        ui->app->timer().checkClockAndSleepAnomaly(30000);
                        ui->app->checkpointActiveSession();
                    }
                } else if (wParam == geo_ids::TMR_IDLE_POLL) {
                    if (ui->app->activeSessionId() > 0 &&
                        ui->app->timer().state == Timer::Working &&
                        ui->app->idle().enabled && !ui->idleAlertOpen) {
                        I idleSec = ui->app->idle().systemIdleSeconds();
                        if (idleSec >= ui->app->idle().thresholdSeconds && idleSec != ui->lastIdleHandled) {
                            ui->lastIdleHandled = idleSec;
                            ui->idleAlertOpen = true;
                            if (ui->app->idle().autoPause) ui->app->pauseTracking();
                            S q = "You have been idle for " + formatDuration(idleSec) +
                                  ".\n\nKeep this time as working time?\n(Choose No to discard it from billable time.)";
                            int ans = MessageBoxW(hwnd, toWide(q).c_str(), L"Idle Time Detected", MB_YESNO | MB_ICONQUESTION);
                            IdleEvent ev;
                            ev.sessionId = ui->app->activeSessionId();
                            ev.employeeId = ui->app->activeEmployeeId();
                            ev.endedUtc = utcSeconds();
                            ev.startedUtc = ev.endedUtc - idleSec;
                            ev.durationSeconds = idleSec;
                            ev.action = (ans == IDYES) ? "kept" : "discarded";
                            ui->app->idle().recordEvent(ev);
                            ui->app->timer().recordIdleMs(idleSec * 1000, ans != IDYES);
                            ui->app->checkpointActiveSession();
                            ui->idleAlertOpen = false;
                        }
                    }
                } else if (wParam == geo_ids::TMR_ACTIVITY_POLL) {
                    bool active = (ui->app->activeSessionId() > 0 && ui->app->timer().state == Timer::Working);
                    ui->app->activity().pollTick(ui->app->activeSessionId(), ui->app->activeEmployeeId(), active, 15);
                } else if (wParam == geo_ids::TMR_AUTO_BACKUP) {
                    if (ui->app->settings().getBool("auto_backup_enabled", true)) {
                        I freqSec = ui->app->settings().getInt("auto_backup_hours", 24) * 3600;
                        if (freqSec < 3600) freqSec = 3600;
                        I now = utcSeconds();
                        if (ui->lastAutoBackupUtc == 0) ui->lastAutoBackupUtc = now;
                        else if (now - ui->lastAutoBackupUtc >= freqSec) {
                            ui->lastAutoBackupUtc = now;
                            ui->app->backups().createBackup("auto");
                            ui->app->backups().enforceRetention(
                                static_cast<int>(ui->app->settings().getInt("backup_keep_count", 14)), 90);
                            ui->app->notifications().notify("backup", "Automatic Backup Complete", "Scheduled backup verified.");
                        }
                    }
                }
                return 0;
            }

            case geo_ids::WM_TRAY_ICON:
                if (lParam == WM_LBUTTONUP) {
                    ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                } else if (lParam == WM_RBUTTONUP && ui) {
                    ui->tray.showContextMenu(hwnd, ui->app->activeSessionId() > 0,
                                             ui->app->timer().state == Timer::Paused);
                }
                return 0;

            case geo_ids::WM_FLOATING_CMD:
                if (!ui) return 0;
                if (wParam == geo_ids::IDC_FLT_PAUSE_RES && ui->app->activeSessionId() > 0) {
                    if (ui->app->timer().state == Timer::Paused) ui->app->resumeTracking();
                    else ui->app->pauseTracking();
                    ui->refreshLiveSummary();
                } else if (wParam == geo_ids::IDC_FLT_STOP) {
                    ui->app->stopTracking();
                    ui->refreshLiveSummary();
                    ui->refreshCurrentPage();
                } else if (wParam == geo_ids::IDC_FLT_OPEN) {
                    ShowWindow(hwnd, SW_RESTORE);
                    SetForegroundWindow(hwnd);
                }
                return 0;

            case WM_COMMAND: {
                if (!ui) return 0;
                int id = LOWORD(wParam);
                int notif = HIWORD(wParam);
                if (id == geo_ids::IDC_EDIT_SEARCH && notif == EN_CHANGE) {
                    ui->refreshCurrentPage();
                    return 0;
                }
                if (id >= geo_ids::IDC_NAV_BASE && id < geo_ids::IDC_NAV_BASE + geo_ids::NAV_COUNT) {
                    ui->activePage = id - geo_ids::IDC_NAV_BASE;
                    ui->refreshCurrentPage();
                    return 0;
                }
                switch (id) {
                    case geo_ids::IDC_BTN_START:
                    case geo_ids::IDM_TRAY_START:
                        if (ui->app->activeSessionId() == 0) {
                            ui->app->startTracking(ui->selectedComboId(ui->cmbEmp, ui->empIds),
                                                   ui->selectedComboId(ui->cmbProj, ui->projIds),
                                                   ui->selectedComboId(ui->cmbTask, ui->taskIds),
                                                   SendMessageW(ui->chkBillable, BM_GETCHECK, 0, 0) == BST_CHECKED,
                                                   ui->getText(ui->editNotes), ui->getText(ui->editTags));
                            ui->refreshLiveSummary();
                            ui->refreshCurrentPage();
                        }
                        break;
                    case geo_ids::IDC_BTN_PAUSE:
                    case geo_ids::IDM_TRAY_PAUSE:
                        ui->app->pauseTracking();
                        ui->refreshLiveSummary();
                        break;
                    case geo_ids::IDC_BTN_RESUME:
                    case geo_ids::IDM_TRAY_RESUME:
                        ui->app->resumeTracking();
                        ui->refreshLiveSummary();
                        break;
                    case geo_ids::IDC_BTN_PAID_BREAK:
                        ui->app->startBreak(true);
                        ui->refreshLiveSummary();
                        break;
                    case geo_ids::IDC_BTN_UNPAID_BRK:
                    case geo_ids::IDM_TRAY_BREAK:
                        ui->app->startBreak(false);
                        ui->refreshLiveSummary();
                        break;
                    case geo_ids::IDC_BTN_STOP:
                    case geo_ids::IDM_TRAY_STOP:
                        ui->app->stopTracking();
                        ui->refreshLiveSummary();
                        ui->refreshCurrentPage();
                        break;
                    case geo_ids::IDC_BTN_POMODORO:
                        if (ui->app->pomodoro().phase == PomodoroTimer::Idle) ui->app->pomodoro().startFocus();
                        else ui->app->pomodoro().stop();
                        ui->refreshLiveSummary();
                        break;
                    case geo_ids::IDC_BTN_QUICK_LAUNCH:
                    case geo_ids::IDM_TRAY_LAUNCHER:
                        ui->quickLauncher();
                        break;
                    case geo_ids::IDC_BTN_FLOATING:
                    case geo_ids::IDM_TRAY_FLOATING:
                        ui->floating.show(!ui->floating.isVisible());
                        ui->floating.savePosition(ui->app->settings());
                        break;
                    case geo_ids::IDC_BTN_THEME:
                        ui->darkTheme = !ui->darkTheme;
                        ui->app->settings().set("theme", ui->darkTheme ? "dark" : "light");
                        ui->applyThemeBrushes();
                        InvalidateRect(hwnd, nullptr, TRUE);
                        break;
                    case geo_ids::IDM_TRAY_OPEN:
                        ShowWindow(hwnd, SW_RESTORE);
                        SetForegroundWindow(hwnd);
                        break;
                    case geo_ids::IDM_TRAY_SETTINGS:
                        ui->activePage = geo_ids::NAV_SETTINGS;
                        ui->refreshCurrentPage();
                        ShowWindow(hwnd, SW_RESTORE);
                        SetForegroundWindow(hwnd);
                        break;
                    case geo_ids::IDM_TRAY_EXIT:
                        if (ui->app->activeSessionId() > 0) {
                            if (MessageBoxW(hwnd, L"An active session is running. Stop tracking and exit?",
                                            L"Confirm Exit", MB_YESNO | MB_ICONQUESTION) != IDYES) break;
                            ui->app->stopTracking();
                        }
                        ui->floating.savePosition(ui->app->settings());
                        DestroyWindow(hwnd);
                        break;
                    case geo_ids::IDC_BTN_ADD:        ui->handlePageAction(1); break;
                    case geo_ids::IDC_BTN_EDIT:       ui->handlePageAction(2); break;
                    case geo_ids::IDC_BTN_DELETE:     ui->handlePageAction(3); break;
                    case geo_ids::IDC_BTN_ARCHIVE:    ui->handlePageAction(4); break;
                    case geo_ids::IDC_BTN_REFRESH:    ui->handlePageAction(5); break;
                    case geo_ids::IDC_BTN_EXPORT_CSV: ui->handlePageAction(6); break;
                }
                return 0;
            }

            case WM_CLOSE:
                if (ui && ui->app->settings().getBool("minimize_to_tray", true)) {
                    ShowWindow(hwnd, SW_HIDE);
                    ui->tray.showBalloon(L"Geo Time Tracker", L"Still running in the system tray.");
                    return 0;
                }
                if (ui && ui->app->activeSessionId() > 0) ui->app->stopTracking();
                if (ui) ui->floating.savePosition(ui->app->settings());
                DestroyWindow(hwnd);
                return 0;

            case WM_DESTROY:
                KillTimer(hwnd, geo_ids::TMR_UI_TICK);
                KillTimer(hwnd, geo_ids::TMR_CHECKPOINT);
                KillTimer(hwnd, geo_ids::TMR_IDLE_POLL);
                KillTimer(hwnd, geo_ids::TMR_ACTIVITY_POLL);
                KillTimer(hwnd, geo_ids::TMR_AUTO_BACKUP);
                UnregisterHotKey(hwnd, geo_ids::HK_START_STOP);
                UnregisterHotKey(hwnd, geo_ids::HK_PAUSE_RESUME);
                UnregisterHotKey(hwnd, geo_ids::HK_QUICK_LAUNCH);
                UnregisterHotKey(hwnd, geo_ids::HK_SHOW_HIDE);
                if (ui) {
                    ui->tray.remove();
                    if (ui->fontUi) DeleteObject(ui->fontUi);
                    if (ui->fontBold) DeleteObject(ui->fontBold);
                    if (ui->fontTimer) DeleteObject(ui->fontTimer);
                    if (ui->brSidebar) DeleteObject(ui->brSidebar);
                    if (ui->brContent) DeleteObject(ui->brContent);
                }
                PostQuitMessage(0);
                return 0;
        }
    } catch (const std::exception& e) {
        MessageBoxW(hwnd, toWide(e.what()).c_str(), L"Geo Time Tracker Error", MB_OK | MB_ICONERROR);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int runMainWindow(HINSTANCE inst, int showCmd, AppController& app) {
    MainUiState ui;
    ui.app = &app;
    ui.inst = inst;
    g_ui = &ui;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = mainWndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"GeoTimeTrackerMainWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(geo_ids::IDI_APP_ICON));
    wc.hIconSm = wc.hIcon;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName,
        L"Geo Time Tracker 1.1.0 — Professional Workforce & Productivity Edition",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1180, 740,
        nullptr, nullptr, inst, nullptr);
    if (!hwnd) throw std::runtime_error("Failed to create main window");

    ShowWindow(hwnd, showCmd);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_ui = nullptr;
    return static_cast<int>(msg.wParam);
}

} // namespace geo

#endif // _WIN32
