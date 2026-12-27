// The grid layout, arranged by place, as Mission Control does it: windows that lie on one another move apart along the line between
// them on the desktop, and where the edges of the room do not let them, all of them get smaller, together, until there is room. What
// came of watching it with windows of known places is in docs\development.md. Only numbers here, nothing of Windows: test\spread.cpp
// checks it by itself.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

struct SpreadWin {
    float fx, fy;            // its centre on the desktop, 0..1 of the screen
    float w, h, foot;        // its size there, and what is to be seen below it (the edges of a stack)
    bool home;               // it has a place on the desktop; the ones without get a row of their own at the bottom
    bool held; float x, y, k;   // it is on show already, with its centre here and this much smaller, and stays about there
};
struct SpreadBox { float x, y, w, h; };   // centre and size of the window itself
struct SpreadRoom { float x, y, w, h, gx, gy, title, S; };   // left, top, size; the gaps; the title above a window; px per px at 1440p

namespace spread {
static constexpr int kMost = 24;            // more than that would be too small to tell apart
static constexpr float kLeast = .2f;        // nor is there any use in making them smaller than this
static constexpr float kStrip = 118;        // the height of the ones without a place, at the most, px at 1440p
struct Way { std::vector<SpreadBox> b; float k = 0; };   // k: how large they are, 1 as on the desktop

// at: where they come from. The boxes that must not meet are a window with its title, what is below it, and half a gap all around.
// home: they go apart as they lay on the desktop; otherwise as they lie by now, which gets them past each other at an edge.
inline Way Apart(const std::vector<SpreadWin>& v, const SpreadRoom& r, const std::vector<SpreadBox>& at, float k, bool home) {
    const int n = (int)v.size(); const float x0 = r.x - r.gx * .5f, y0 = r.y - r.gy * .5f, x1 = r.x + r.w + r.gx * .5f, y1 = r.y + r.h + r.gy * .5f; Way o; o.b = at; std::vector<SpreadBox> m(n);
    for (int turn = 0; turn < 1500 && k >= kLeast; ++turn) {
        bool wall = turn > 600, met = false; for (int i = 0; i < n; ++i) { SpreadBox& q = o.b[i]; q.w = v[i].w * k + r.gx; q.h = v[i].h * k + r.title + v[i].foot + r.gy; q.x += m[i].x; q.y += m[i].y; m[i] = {};
            const float x = std::clamp(q.x, x0 + q.w * .5f, std::max(x0 + q.w * .5f, x1 - q.w * .5f)), y = std::clamp(q.y, y0 + q.h * .5f, std::max(y0 + q.h * .5f, y1 - q.h * .5f)); wall |= std::fabs(x - q.x) + std::fabs(y - q.y) > .01f; q.x = x; q.y = y; }
        for (int i = 0; i < n; ++i) for (int j = i + 1; j < n; ++j) {
            const SpreadBox &a = o.b[i], &b = o.b[j]; const float dx = b.x - a.x, dy = b.y - a.y, mx = (a.w + b.w) * .5f, my = (a.h + b.h) * .5f; if (std::fabs(dx) >= mx - .5f || std::fabs(dy) >= my - .5f) continue; met = true;
            float ux = home ? at[j].x - at[i].x : dx, uy = home ? at[j].y - at[i].y : dy; if (std::fabs(ux) + std::fabs(uy) < .5f) ux = uy = -1;   // in the very same place: the one in front goes down and to the right
            const float l = std::hypot(ux, uy); ux /= l; uy /= l; const float tx = std::fabs(ux) > .001f ? (mx - (ux > 0 ? dx : -dx)) / std::fabs(ux) : 1e9f, ty = std::fabs(uy) > .001f ? (my - (uy > 0 ? dy : -dy)) / std::fabs(uy) : 1e9f, t = std::min(tx, ty) * .15f;
            m[i].x -= ux * t; m[i].y -= uy * t; m[j].x += ux * t; m[j].y += uy * t; }
        if (!met) { o.k = k; for (int i = 0; i < n; ++i) o.b[i] = {o.b[i].x, o.b[i].y + (r.title - v[i].foot) * .5f, v[i].w * k, v[i].h * k}; return o; }
        if (wall) k *= n > 10 ? .9985f : .997f;   // slower where many have to get past each other
    }
    return o;
}
inline Way Places(const std::vector<SpreadWin>& v, const SpreadRoom& r) {
    const int n = (int)v.size(); std::vector<SpreadBox> at(n); float k = 1, fit = 1; bool held = false;
    for (int i = 0; i < n; ++i) { const SpreadWin& w = v[i]; at[i] = {w.held ? w.x : r.x + w.fx * r.w, w.held ? w.y - (r.title - w.foot) * .5f : r.y + w.fy * r.h, 0, 0}; if (w.held) { held = true; k = std::min(k, w.k); } fit = std::min({fit, r.w / w.w, (r.h - r.title - w.foot) / w.h}); }
    if (fit < 1) k = std::min(k, fit * .95f); Way a = Apart(v, r, at, k, true); if (held && a.k > 0) return a;
    if (n > 1 && a.k < k) { Way b = Apart(v, r, at, k, false); if (b.k > a.k * 1.03f) a = std::move(b);
        // Many in one place, or in one line, get in each other's way there: once more from a little beside each other.
        for (int i = 0; i < n; ++i) { const float c = 20 * r.S * std::sqrt(i + 1.f), t = i * 2.4f + .78f; at[i].x += c * std::cos(t); at[i].y += c * std::sin(t); } b = Apart(v, r, at, k, true); if (b.k > a.k * 1.1f) a = std::move(b); }
    return a;
}
}   // namespace spread

// Where each window goes. False: there are too many to do this well, or none has a place; then they are better off in rows that scroll.
inline bool Spread(const std::vector<SpreadWin>& v, SpreadRoom r, std::vector<SpreadBox>& o) {
    using namespace spread; std::vector<SpreadWin> a, b; for (auto& w : v) (w.home ? a : b).push_back(w); if (a.empty() || (int)v.size() > kMost) return false;
    const float strip = kStrip * r.S, bottom = r.y + r.h; if (!b.empty()) r.h -= strip + r.title + r.gy; const Way p = Places(a, r); if (!(p.k > 0)) return false;
    float all = -r.gx; for (auto& w : b) all += strip * std::min(w.w / w.h, 2.2f) + r.gx; const float k = std::min(1.f, r.w / std::max(1.f, all)); if (k < .5f) return false; float x = r.x + (r.w - all * k) * .5f; o.clear(); size_t n = 0;
    for (auto& w : v) if (w.home) o.push_back(p.b[n++]); else { const float wd = strip * std::min(w.w / w.h, 2.2f) * k; o.push_back({x + wd * .5f, bottom - strip * .5f, wd, wd * w.h / w.w}); x += wd + r.gx * k; }
    return true;
}
// The nearest window that way (dx, dy: one of them -1 or 1), or -1. First of the ones straight ahead, that is, beside this one for some
// of its height, or above or below it for some of its width; with none there, of the ones roughly that way; then
// of all on that side.
inline int SpreadNext(const std::vector<SpreadBox>& o, int i, int dx, int dy) {
    for (int pass = 0; pass < 3; ++pass) { int to = -1; float best = 1e9f; for (int j = 0; j < (int)o.size(); ++j) { if (j == i) continue; const float x = o[j].x - o[i].x, y = o[j].y - o[i].y, along = x * dx + y * dy, aside = std::fabs(dx ? y : x), a = dx ? o[i].h : o[i].w, b = dx ? o[j].h : o[j].w, shared = (a + b) * .5f - aside; if (along <= 4) continue;
        if (pass == 0 ? shared < .1f * std::min(a, b) || along < aside * .5f : pass == 1 && aside > along * 2.2f) continue; const float d = along + 2 * std::max(0.f, -shared) + .3f * aside; if (d < best) { best = d; to = j; } } if (to >= 0) return to; }
    return -1;
}
// The same, but every window can be reached: one that is the nearest to none is where the way goes from the window it leads back to.
inline int SpreadGo(const std::vector<SpreadBox>& o, int i, int dx, int dy) {
    const int n = (int)o.size(), to = SpreadNext(o, i, dx, dy); std::vector<char> led(n); for (int k = 0; k < n; ++k) for (int d = 0; d < 4; ++d) if (const int j = SpreadNext(o, k, d == 0 ? 1 : d == 1 ? -1 : 0, d == 2 ? 1 : d == 3 ? -1 : 0); j >= 0) led[j] = 1;
    for (int j = 0; j < n; ++j) if (j != i && !led[j] && SpreadNext(o, j, -dx, -dy) == i) return j;
    return to;
}
