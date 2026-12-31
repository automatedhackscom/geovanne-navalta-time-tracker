#include "ui.hpp"
#include "resource_ids.hpp"

#ifdef _WIN32

namespace geo {

FloatingTimer::~FloatingTimer() {
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

bool FloatingTimer::create(HINSTANCE inst, HWND parentOwner) {
    if (hwnd_) return true;
    owner_ = parentOwner;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
    wc.hbrBackground = CreateSolidBrush(RGB(17, 24, 39));
    wc.lpszClassName = L"GeoFloatingTimerClass";
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
        L"GeoFloatingTimerClass", L"Geo Timer",
        WS_POPUP | WS_BORDER,
        100, 100, 260, 82,
        parentOwner, nullptr, inst, this);
    if (!hwnd_) return false;
    setOpacity(235);
    return true;
}

void FloatingTimer::show(bool visible) {
    if (!hwnd_) return;
    ShowWindow(hwnd_, visible ? SW_SHOWNOACTIVATE : SW_HIDE);
}

bool FloatingTimer::isVisible() const {
    return hwnd_ && IsWindowVisible(hwnd_);
}

void FloatingTimer::setOpacity(unsigned char alpha) {
    if (!hwnd_) return;
    if (alpha < 60) alpha = 60;
    SetLayeredWindowAttributes(hwnd_, 0, alpha, LWA_ALPHA);
}

void FloatingTimer::updateDisplay(const S& projectText, const S& elapsedText,
                                  const S& stateText, bool paused) {
    projectText_ = projectText;
    elapsedText_ = elapsedText;
    stateText_ = stateText;
    paused_ = paused;
    if (btnPause_) {
        SetWindowTextW(btnPause_, paused_ ? L"Resume" : L"Pause");
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

void FloatingTimer::savePosition(SettingsManager& settings) {
    if (!hwnd_) return;
    RECT rc{};
    if (GetWindowRect(hwnd_, &rc)) {
        settings.setInt("floating_x", rc.left);
        settings.setInt("floating_y", rc.top);
        settings.setBool("floating_visible", isVisible());
    }
}

void FloatingTimer::restorePosition(SettingsManager& settings) {
    if (!hwnd_) return;
    int x = static_cast<int>(settings.getInt("floating_x", 100));
    int y = static_cast<int>(settings.getInt("floating_y", 100));
    // Clamp inside virtual screen so multi-monitor unplugs never hide the widget offscreen
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (x < vx || x > vx + vw - 60) x = 100;
    if (y < vy || y > vy + vh - 40) y = 100;
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    int alpha = static_cast<int>(settings.getInt("floating_opacity", 235));
    setOpacity(static_cast<unsigned char>(std::clamp(alpha, 60, 255)));
}

LRESULT CALLBACK FloatingTimer::wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    FloatingTimer* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = reinterpret_cast<FloatingTimer*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<FloatingTimer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    switch (msg) {
        case WM_CREATE: {
            if (self) {
                self->btnPause_ = CreateWindowExW(0, L"BUTTON", L"Pause",
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                    12, 49, 74, 24, hwnd, (HMENU)(INT_PTR)geo_ids::IDC_FLT_PAUSE_RES,
                    GetModuleHandleW(nullptr), nullptr);
                self->btnStop_ = CreateWindowExW(0, L"BUTTON", L"Stop",
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                    92, 49, 64, 24, hwnd, (HMENU)(INT_PTR)geo_ids::IDC_FLT_STOP,
                    GetModuleHandleW(nullptr), nullptr);
                self->btnOpen_ = CreateWindowExW(0, L"BUTTON", L"Open",
                    WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                    162, 49, 86, 24, hwnd, (HMENU)(INT_PTR)geo_ids::IDC_FLT_OPEN,
                    GetModuleHandleW(nullptr), nullptr);
                HFONT f = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
                SendMessageW(self->btnPause_, WM_SETFONT, (WPARAM)f, TRUE);
                SendMessageW(self->btnStop_, WM_SETFONT, (WPARAM)f, TRUE);
                SendMessageW(self->btnOpen_, WM_SETFONT, (WPARAM)f, TRUE);
            }
            return 0;
        }
        case WM_NCHITTEST: {
            LRESULT hit = DefWindowProcW(hwnd, msg, wParam, lParam);
            return (hit == HTCLIENT) ? HTCAPTION : hit;
        }
        case WM_COMMAND:
            if (self && self->owner_) {
                PostMessageW(self->owner_, geo_ids::WM_FLOATING_CMD, LOWORD(wParam), 0);
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            HBRUSH bg = CreateSolidBrush(RGB(17, 24, 39));
            FillRect(hdc, &rc, bg);
            DeleteObject(bg);
            SetBkMode(hdc, TRANSPARENT);
            if (self) {
                HFONT fTitle = CreateFontW(-12, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0,
                    DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
                HFONT fTime = CreateFontW(-20, 0, 0, 0, FW_BOLD, 0, 0, 0,
                    DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
                SelectObject(hdc, fTitle);
                SetTextColor(hdc, RGB(156, 163, 175));
                RECT rTop{12, 6, 248, 22};
                S line = self->projectText_.empty() ? self->stateText_ : (self->projectText_ + " | " + self->stateText_);
                DrawTextW(hdc, toWide(line).c_str(), -1, &rTop, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                SelectObject(hdc, fTime);
                SetTextColor(hdc, RGB(52, 211, 153));
                RECT rTime{12, 21, 248, 46};
                DrawTextW(hdc, toWide(self->elapsedText_).c_str(), -1, &rTime, DT_LEFT | DT_SINGLELINE);
                DeleteObject(fTitle);
                DeleteObject(fTime);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace geo

#endif // _WIN32
