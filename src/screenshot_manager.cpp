#include "monitoring.hpp"
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <random>

#ifdef _WIN32
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#endif

namespace fs = std::filesystem;

namespace geo {

ScreenshotManager::ScreenshotManager(DB& db, const S& storageDir)
    : db_(db), storageDir_(storageDir) {
    std::error_code ec;
    fs::create_directories(fs::path(storageDir_), ec);
}

bool ScreenshotManager::isConsented() const {
    auto r = db_.query("SELECT value FROM settings WHERE key='screenshot_consent' LIMIT 1");
    return !r.empty() && r[0][0] == "1";
}

void ScreenshotManager::setConsent(bool consented) {
    db_.run("INSERT OR REPLACE INTO settings(key,value) VALUES('screenshot_consent',?)",
            {consented ? "1" : "0"});
    if (!consented) setEnabled(false);
    db_.audit("PRIVACY", "screenshot_consent", 0, "", consented ? "granted" : "revoked");
}

bool ScreenshotManager::isEnabled() const {
    if (!isConsented()) return false;
    auto r = db_.query("SELECT value FROM settings WHERE key='screenshot_enabled' LIMIT 1");
    return !r.empty() && r[0][0] == "1";
}

void ScreenshotManager::setEnabled(bool enabled) {
    if (enabled && !isConsented()) {
        throw std::runtime_error("Explicit employee consent is required before enabling screenshot capture.");
    }
    db_.run("INSERT OR REPLACE INTO settings(key,value) VALUES('screenshot_enabled',?)",
            {enabled ? "1" : "0"});
}

int ScreenshotManager::nextIntervalSeconds() const {
    int base = std::max(60, intervalSeconds);
    if (!randomizeInterval) return base;
    static thread_local std::mt19937 rng(static_cast<unsigned int>(std::time(nullptr)));
    std::uniform_int_distribution<int> dist(base * 7 / 10, base * 13 / 10);
    return dist(rng);
}

#ifdef _WIN32
static int getJpegEncoderClsid(CLSID* pClsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    std::vector<BYTE> buf(size);
    auto* pInfo = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(num, size, pInfo);
    for (UINT j = 0; j < num; ++j) {
        if (wcscmp(pInfo[j].MimeType, L"image/jpeg") == 0) {
            *pClsid = pInfo[j].Clsid;
            return static_cast<int>(j);
        }
    }
    return -1;
}

static void applyBoxBlur(Gdiplus::Bitmap& bmp) {
    // Lightweight downscale/upscale pixelation blur for privacy protection
    UINT w = bmp.GetWidth(), h = bmp.GetHeight();
    if (w < 16 || h < 16) return;
    UINT sw = std::max<UINT>(1, w / 16), sh = std::max<UINT>(1, h / 16);
    Gdiplus::Bitmap small(sw, sh, PixelFormat24bppRGB);
    {
        Gdiplus::Graphics g1(&small);
        g1.SetInterpolationMode(Gdiplus::InterpolationModeBilinear);
        g1.DrawImage(&bmp, 0, 0, static_cast<INT>(sw), static_cast<INT>(sh));
    }
    {
        Gdiplus::Graphics g2(&bmp);
        g2.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
        g2.DrawImage(&small, 0, 0, static_cast<INT>(w), static_cast<INT>(h));
    }
}
#endif

bool ScreenshotManager::captureNow(I sessionId, I employeeId, I projectId, S* outPath) {
    if (!isEnabled()) return false; // Hard consent & enabled guard
#ifdef _WIN32
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput gsi;
    if (Gdiplus::GdiplusStartup(&token, &gsi, nullptr) != Gdiplus::Ok) return false;

    bool ok = false;
    I now = utcSeconds();
    S fname = "shot_" + std::to_string(now) + "_" + std::to_string(sessionId) + ".jpg";
    fs::path fullPath = fs::path(storageDir_) / fname;

    int x = multiMonitor ? GetSystemMetrics(SM_XVIRTUALSCREEN) : 0;
    int y = multiMonitor ? GetSystemMetrics(SM_YVIRTUALSCREEN) : 0;
    int w = multiMonitor ? GetSystemMetrics(SM_CXVIRTUALSCREEN) : GetSystemMetrics(SM_CXSCREEN);
    int h = multiMonitor ? GetSystemMetrics(SM_CYVIRTUALSCREEN) : GetSystemMetrics(SM_CYSCREEN);

    HDC hScreen = GetDC(nullptr);
    HDC hMem = CreateCompatibleDC(hScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hScreen, w, h);
    if (hScreen && hMem && hBmp) {
        HGDIOBJ old = SelectObject(hMem, hBmp);
        // CAPTUREBLT omitted to respect Windows protected content surfaces
        BitBlt(hMem, 0, 0, w, h, hScreen, x, y, SRCCOPY);
        SelectObject(hMem, old);

        Gdiplus::Bitmap bmp(hBmp, nullptr);
        if (blurEnabled) applyBoxBlur(bmp);

        CLSID jpgClsid{};
        if (getJpegEncoderClsid(&jpgClsid) >= 0) {
            ULONG qual = static_cast<ULONG>(std::clamp(jpegQuality, 20, 95));
            Gdiplus::EncoderParameters ep{};
            ep.Count = 1;
            ep.Parameter[0].Guid = Gdiplus::EncoderQuality;
            ep.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
            ep.Parameter[0].NumberOfValues = 1;
            ep.Parameter[0].Value = &qual;
            std::wstring wpath = fullPath.wstring();
            if (bmp.Save(wpath.c_str(), &jpgClsid, &ep) == Gdiplus::Ok) {
                std::error_code ec;
                I sz = static_cast<I>(fs::file_size(fullPath, ec));
                S pathUtf8 = fullPath.u8string();
                S sql = "INSERT INTO screenshots(session_id,employee_id,project_id,file_path,"
                        "captured_utc,file_size_bytes,blurred,monitor_index) VALUES(";
                std::vector<S> args;
                if (sessionId > 0) { sql += "?,"; args.push_back(std::to_string(sessionId)); } else sql += "NULL,";
                if (employeeId > 0) { sql += "?,"; args.push_back(std::to_string(employeeId)); } else sql += "NULL,";
                if (projectId > 0) { sql += "?,"; args.push_back(std::to_string(projectId)); } else sql += "NULL,";
                sql += "?,?,?,?,?)";
                args.push_back(pathUtf8);
                args.push_back(std::to_string(now));
                args.push_back(std::to_string(sz));
                args.push_back(blurEnabled ? "1" : "0");
                args.push_back(multiMonitor ? "-1" : "0");
                db_.run(sql, args);
                if (outPath) *outPath = pathUtf8;
                ok = true;
            }
        }
    }
    if (hBmp) DeleteObject(hBmp);
    if (hMem) DeleteDC(hMem);
    if (hScreen) ReleaseDC(nullptr, hScreen);
    Gdiplus::GdiplusShutdown(token);
    if (ok) enforceRetention();
    return ok;
#else
    (void)sessionId; (void)employeeId; (void)projectId; (void)outPath;
    return false;
#endif
}

std::vector<ScreenshotRecord> ScreenshotManager::list(I startUtc, I endUtc, I employeeId) {
    S sql = "SELECT id,COALESCE(session_id,0),COALESCE(employee_id,0),COALESCE(project_id,0),"
            "file_path,captured_utc,file_size_bytes,blurred,monitor_index "
            "FROM screenshots WHERE 1=1";
    std::vector<S> args;
    if (startUtc > 0) { sql += " AND captured_utc>=?"; args.push_back(std::to_string(startUtc)); }
    if (endUtc > 0) { sql += " AND captured_utc<=?"; args.push_back(std::to_string(endUtc)); }
    if (employeeId > 0) { sql += " AND employee_id=?"; args.push_back(std::to_string(employeeId)); }
    sql += " ORDER BY captured_utc DESC LIMIT 200";
    std::vector<ScreenshotRecord> out;
    for (const auto& r : db_.query(sql, args)) {
        ScreenshotRecord s;
        s.id = parseLongSafe(r[0]);
        s.sessionId = parseLongSafe(r[1]);
        s.employeeId = parseLongSafe(r[2]);
        s.projectId = parseLongSafe(r[3]);
        s.filePath = r[4];
        s.capturedUtc = parseLongSafe(r[5]);
        s.fileSizeBytes = parseLongSafe(r[6]);
        s.blurred = parseLongSafe(r[7]) != 0;
        s.monitorIndex = static_cast<int>(parseLongSafe(r[8]));
        out.push_back(s);
    }
    return out;
}

bool ScreenshotManager::deleteScreenshot(I id) {
    auto r = db_.query("SELECT file_path FROM screenshots WHERE id=?", {std::to_string(id)});
    if (r.empty()) return false;
    std::error_code ec;
    fs::remove(fs::path(r[0][0]), ec);
    db_.run("DELETE FROM screenshots WHERE id=?", {std::to_string(id)});
    db_.audit("DELETE", "screenshot", id, r[0][0], "");
    return true;
}

int ScreenshotManager::enforceRetention() {
    int deleted = 0;
    // Age-based cleanup
    if (retentionDays > 0) {
        I cutoff = utcSeconds() - static_cast<I>(retentionDays) * 86400;
        auto old = db_.query("SELECT id,file_path FROM screenshots WHERE captured_utc<?",
                             {std::to_string(cutoff)});
        for (const auto& r : old) {
            std::error_code ec;
            fs::remove(fs::path(r[1]), ec);
            db_.run("DELETE FROM screenshots WHERE id=?", {r[0]});
            deleted++;
        }
    }
    // Storage-limit cleanup (oldest first)
    if (storageLimitMB > 0) {
        I limitBytes = storageLimitMB * 1024 * 1024;
        auto rows = db_.query("SELECT id,file_path,file_size_bytes FROM screenshots ORDER BY captured_utc DESC");
        I running = 0;
        for (const auto& r : rows) {
            I sz = parseLongSafe(r[2]);
            running += sz;
            if (running > limitBytes) {
                std::error_code ec;
                fs::remove(fs::path(r[1]), ec);
                db_.run("DELETE FROM screenshots WHERE id=?", {r[0]});
                deleted++;
            }
        }
    }
    return deleted;
}

} // namespace geo
