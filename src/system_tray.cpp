#include "ui.hpp"
#include "resource_ids.hpp"

#ifdef _WIN32

namespace geo {

SystemTray::~SystemTray() {
    remove();
}

bool SystemTray::install(HWND hwnd, HICON icon, const wchar_t* tooltip) {
    if (installed_) return true;
    nid_ = {};
    nid_.cbSize = sizeof(NOTIFYICONDATAW);
    nid_.hWnd = hwnd;
    nid_.uID = 1;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = geo_ids::WM_TRAY_ICON;
    nid_.hIcon = icon ? icon : LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(nid_.szTip, tooltip ? tooltip : L"Geo Time Tracker", _TRUNCATE);
    installed_ = Shell_NotifyIconW(NIM_ADD, &nid_) == TRUE;
    return installed_;
}

void SystemTray::remove() {
    if (!installed_) return;
    Shell_NotifyIconW(NIM_DELETE, &nid_);
    installed_ = false;
}

void SystemTray::updateTooltip(const wchar_t* tooltip) {
    if (!installed_) return;
    nid_.uFlags = NIF_TIP;
    wcsncpy_s(nid_.szTip, tooltip ? tooltip : L"Geo Time Tracker", _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void SystemTray::showBalloon(const wchar_t* title, const wchar_t* message) {
    if (!installed_) return;
    nid_.uFlags = NIF_INFO;
    nid_.dwInfoFlags = NIIF_INFO;
    wcsncpy_s(nid_.szInfoTitle, title ? title : L"Geo Time Tracker", _TRUNCATE);
    wcsncpy_s(nid_.szInfo, message ? message : L"", _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void SystemTray::showContextMenu(HWND hwnd, bool sessionActive, bool paused) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_OPEN, L"Open Dashboard");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (sessionActive ? MF_GRAYED : MF_ENABLED),
                geo_ids::IDM_TRAY_START, L"Start Tracking");
    if (sessionActive && !paused) {
        AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_PAUSE, L"Pause");
    } else if (sessionActive && paused) {
        AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_RESUME, L"Resume");
    } else {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, geo_ids::IDM_TRAY_PAUSE, L"Pause");
    }
    AppendMenuW(menu, MF_STRING | (sessionActive ? MF_ENABLED : MF_GRAYED),
                geo_ids::IDM_TRAY_BREAK, L"Start Unpaid Break");
    AppendMenuW(menu, MF_STRING | (sessionActive ? MF_ENABLED : MF_GRAYED),
                geo_ids::IDM_TRAY_STOP, L"Stop Tracking");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_FLOATING, L"Toggle Floating Timer");
    AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_LAUNCHER, L"Quick Tracking Launcher");
    AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_SETTINGS, L"Settings");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, geo_ids::IDM_TRAY_EXIT, L"Exit Application");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

} // namespace geo

#endif // _WIN32
