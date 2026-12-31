#include "ui.hpp"

#ifdef _WIN32
#include <commctrl.h>
#include <filesystem>

namespace fs = std::filesystem;

static geo::S resolveDataRoot(PWSTR cmdLine, bool& portableMode) {
    portableMode = false;
    std::wstring cmd(cmdLine ? cmdLine : L"");
    if (cmd.find(L"--portable") != std::wstring::npos) {
        portableMode = true;
    }
    wchar_t exeBuf[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exeBuf, MAX_PATH);
    fs::path exeDir = fs::path(exeBuf).parent_path();
    if (fs::exists(exeDir / L"portable.flag")) {
        portableMode = true;
    }
    if (portableMode) {
        fs::path pRoot = exeDir / L"GeoTimeTrackerData";
        fs::create_directories(pRoot);
        return geo::toUtf8(pRoot.wstring());
    }
    wchar_t localBuf[32768]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", localBuf, 32768);
    if (!n || n >= 32768) {
        throw std::runtime_error("LOCALAPPDATA environment variable is unavailable");
    }
    fs::path appRoot = fs::path(localBuf) / L"GeoTimeTracker";
    fs::create_directories(appRoot);
    return geo::toUtf8(appRoot.wstring());
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmdLine, int showCmd) {
    // Enable PerMonitorV2 DPI awareness dynamically on Windows 10/11
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_PROGRESS_CLASS | ICC_DATE_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\GeoTimeTracker_SingleInstance_v110");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"GeoTimeTrackerMainWindow", nullptr);
        if (existing) {
            ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        } else {
            MessageBoxW(nullptr, L"Geo Time Tracker is already running.", L"Geo Time Tracker", MB_OK | MB_ICONINFORMATION);
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    int exitCode = 0;
    try {
        bool portable = false;
        geo::S dataRoot = resolveDataRoot(cmdLine, portable);
        geo::AppController app(dataRoot, portable);
        exitCode = geo::runMainWindow(inst, showCmd, app);
    } catch (const std::exception& e) {
        MessageBoxW(nullptr, geo::toWide(e.what()).c_str(),
                    L"Geo Time Tracker - Startup Error", MB_OK | MB_ICONERROR);
        exitCode = 1;
    }

    CloseHandle(mutex);
    return exitCode;
}
#else
int main() {
    return 0;
}
#endif
