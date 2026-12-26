// Shared helpers: clock, log, config, springs, screen-space perspective maths.
#pragma once
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "app.h"
#include "inifile.h"

inline double NowMs() {
    static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / f.QuadPart; }();
    LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart * k;
}
inline double QpcToMs(LONGLONG q) {
    static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1000.0 / f.QuadPart; }();
    return q * k;
}
// This process is not to be slowed down to save power. Windows 10 does not know the second flag and then refuses both.
inline void FullSpeed() {
    for (ULONG what : {PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED}) {
        PROCESS_POWER_THROTTLING_STATE pt{PROCESS_POWER_THROTTLING_CURRENT_VERSION, what, 0}; if (SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &pt, sizeof pt)) return;
    }
}
inline std::wstring ExePath() { return ModulePath(); }
inline std::wstring ExeDir() { return ModuleDir(); }
inline void Log(const wchar_t* f, ...) {
    static std::mutex m; std::lock_guard<std::mutex> l(m);
    wchar_t b[2048]; va_list a; va_start(a, f); _vsnwprintf_s(b, _TRUNCATE, f, a); va_end(a);
    SYSTEMTIME t; GetLocalTime(&t);
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, (ExeDir() + L"DesktopTilt.log").c_str(), L"a, ccs=UTF-8") || !fp) return;
    fwprintf(fp, L"%02d:%02d:%02d.%03d %ls\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, b); fclose(fp);
}

// A HWND alone can be reused after a window closes. Retain the thread/process identity
// at enumeration, and validate it again before posting an action or attaching a capture.
struct WindowId {
    HWND h = nullptr; DWORD pid = 0, tid = 0;
    static WindowId Read(HWND h) { DWORD p = 0; const DWORD t = h ? GetWindowThreadProcessId(h, &p) : 0; return p && t ? WindowId{h, p, t} : WindowId{}; }
    bool operator==(const WindowId& b) const { return h == b.h && pid == b.pid && tid == b.tid; }
    bool operator!=(const WindowId& b) const { return !(*this == b); }
    bool Valid() const { return h && pid && tid; }
    bool Matches() const { return Valid() && *this == Read(h); }
};
// ---- config: flat key=value, '#' or ';' comments. Reloaded on open when the file changed.
struct Config {
    std::map<std::string, std::string> kv; FILETIME stamp{}; uint64_t bytes = 0; bool loaded = false;
    std::wstring path = ExeDir() + L"DesktopTilt.ini";
    bool Changed() const {
        WIN32_FILE_ATTRIBUTE_DATA d{};
        return GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) &&
               (!loaded || CompareFileTime(&d.ftLastWriteTime, &stamp) || ((uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow) != bytes);
    }
    bool Reload() {
        if (!Changed()) return false;
        FILETIME time{}; std::string data;
        if (!IniFile::Read(path, data, &time, IniFile::kIniLimit)) return false;
        std::map<std::string, std::string> next;
        IniFile::EachLine(data, [&](std::string_view line) {
            std::string_view key, val; if (IniFile::SplitView(line, key, val)) next[std::string(key)] = val;
        });
        stamp = time; bytes = data.size(); loaded = true; kv.swap(next); return true;
    }
    float F(const char* k, float def, float lo = -1e9f, float hi = 1e9f) const {
        auto i = kv.find(k); if (i == kv.end()) return def;
        char* e; float v = strtof(i->second.c_str(), &e); if (e == i->second.c_str() || *e != 0 || !std::isfinite(v)) return def;
        return std::clamp(v, lo, hi);
    }
    std::string S(const char* k, const char* def) const { auto i = kv.find(k); return i == kv.end() ? def : i->second; }
};

// ---- spring with an exact step, so the result does not depend on the frame rate and a
// changed target always continues from the current position and velocity.
struct Spring {
    float x = 0, v = 0, target = 0;
    static float Omega(float ms) { return 5.83f / (std::max(ms, 30.f) / 1000.f); }  // 98% there after ms
    void Step(float dt, float w, float z = 1.f) {
        const float d = x - target;
        if (z >= 0.999f) {
            const float c = v + w * d, e = std::exp(-w * dt);
            x = target + (d + c * dt) * e; v = (v - c * w * dt) * e;
        } else {
            const float wd = w * std::sqrt(1 - z * z), e = std::exp(-z * w * dt), cs = std::cos(wd * dt), sn = std::sin(wd * dt);
            const float b = (v + z * w * d) / wd;
            x = target + e * (d * cs + b * sn);
            v = e * (v * cs - (z * w * b + wd * d) * sn);
        }
    }
    bool Rest(float ex = 2e-4f, float ev = 4e-3f) const { return std::fabs(x - target) < ex && std::fabs(v) < ev; }
    void Snap() { x = target; v = 0; }
};

// ---- perspective. The eye sits D pixels in front of the screen, so a plane at z = 0 with no
// tilt maps 1:1 onto the monitor's pixels: that is the pose the animation starts and ends in.
struct Plane {           // clip = a + b * qx + c * qy, q in pixels on the plane
    float a[4], b[4], c[4];
};
struct Pose { float x = 0, y = 0, z = 0, yaw = 0, pitch = 0; };  // px relative to the screen centre, radians
inline Pose Lerp(const Pose& p, const Pose& q, float t) {
    return {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t, p.yaw + (q.yaw - p.yaw) * t, p.pitch + (q.pitch - p.pitch) * t};
}
// sx, sy: where the plane's centre lands on screen (0..1); scale: size there.
inline Pose MakePose(float sx, float sy, float scale, float yawDeg, float pitchDeg, float W, float H, float D) {
    const float k = 1.f / std::max(scale, 0.05f), r = 3.14159265f / 180.f;
    return {(sx - .5f) * W * k, (sy - .5f) * H * k, D * (k - 1.f), yawDeg * r, pitchDeg * r};
}
inline Plane MakePlane(const Pose& p, float W, float H, float D) {
    const float cy = std::cos(p.yaw), sy = std::sin(p.yaw), cp = std::cos(p.pitch), sp = std::sin(p.pitch);
    auto put = [&](float* o, float x, float y, float z, float w0) { const float w = w0 + z / D; o[0] = 2 * x / W; o[1] = -2 * y / H; o[2] = .5f * w; o[3] = w; };
    Plane r;
    put(r.a, p.x, p.y, p.z, 1.f);
    put(r.b, cy, 0, sy, 0.f);                    // +yaw: right edge recedes, the plane faces right
    put(r.c, sy * sp, cp, -cy * sp, 0.f);        // +pitch: bottom edge comes closer, the plane faces up
    return r;
}
// Screen pixel -> plane pixel.
inline bool Unproject(const Plane& p, float mx, float my, float W, float H, float& qx, float& qy) {
    const float nx = 2 * mx / W - 1, ny = 1 - 2 * my / H;
    const float a = p.b[0] - nx * p.b[3], b = p.c[0] - nx * p.c[3], e = -(p.a[0] - nx * p.a[3]);
    const float c = p.b[1] - ny * p.b[3], d = p.c[1] - ny * p.c[3], f = -(p.a[1] - ny * p.a[3]);
    const float det = a * d - b * c; if (std::fabs(det) < 1e-12f) return false;
    qx = (e * d - b * f) / det; qy = (a * f - e * c) / det; return true;
}
