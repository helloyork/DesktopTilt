// Checks src\spread.h by itself, with made-up desktops: no window covers another or leaves the room, small steps when one opens or
// closes, and every window can be reached with the four keys. Prints what fails and how long the layouts took. Shows nothing.
#include "../src/spread.h"
#include <chrono>
#include <cstdio>
#include <random>
static const float W = 2560, H = 1440, T = 38;
static const SpreadRoom kRoom{-1236, -664, 2472, 1111, 26.4f, 13.2f, T, 1};
static std::vector<SpreadWin> Desk(int n, unsigned seed) {
    std::mt19937 g(seed); auto u = [&](float a, float b) { return a + (b - a) * float(g() / 4294967296.); }; std::vector<SpreadWin> v;
    for (int i = 0; i < n; ++i) { SpreadWin w{.5f, .5f, W, 1392, 0, true, false, 0, 0, 1}; const float k = u(0, 1); if (k > .15f) { w.w = u(300, 1700); w.h = std::clamp(w.w * u(.3f, 2.5f), 200.f, 1300.f); w.fx = u(.1f, .9f); w.fy = u(.1f, .9f); } if (k > .9f) w.home = false; if (k > .4f && k < .5f) w.foot = 18; v.push_back(w); } return v;
}
static bool Good(const std::vector<SpreadWin>& v, const std::vector<SpreadBox>& o) {
    if (o.size() != v.size()) return false; const float l = kRoom.x - 1, r = kRoom.x + kRoom.w + 1, t = kRoom.y - 1, b = kRoom.y + kRoom.h + 1;
    for (size_t i = 0; i < o.size(); ++i) { const auto& a = o[i]; if (!(a.w > 0) || !(a.h > 0) || a.x - a.w / 2 < l || a.x + a.w / 2 > r || a.y - a.h / 2 - T < t || a.y + a.h / 2 + v[i].foot > b || std::fabs(a.w / a.h - v[i].w / v[i].h) > .02f * a.w / a.h || a.w > v[i].w + 1 && v[i].home) return false;
        for (size_t j = 0; j < i; ++j) { const auto& c = o[j]; if (std::fabs(a.x - c.x) < (a.w + c.w) / 2 - 1 && std::max(a.y - a.h / 2 - T, c.y - c.h / 2 - T) < std::min(a.y + a.h / 2 + v[i].foot, c.y + c.h / 2 + v[j].foot) - 1) return false; } }
    return true;
}
int main() {
    int bad = 0; for (int n : {1, 2, 3, 5, 8, 12, 16, 20, 24}) {
        int rows = 0, wrong = 0, lost = 0, wrongHeld = 0, held = 0; double most = 0, sum = 0, step = 0, fresh = 0; const int R = 150;
        for (int k = 0; k < R; ++k) { auto v = Desk(n, 100 * n + k); std::vector<SpreadBox> o; const auto a = std::chrono::steady_clock::now(); const bool ok = Spread(v, kRoom, o); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); most = std::max(most, ms); sum += ms; if (!ok) { ++rows; continue; } if (!Good(v, o)) ++wrong;
            for (int i = 0; i < n; ++i) { std::vector<char> seen(n); std::vector<int> q{i}; seen[i] = 1; for (size_t m = 0; m < q.size(); ++m) for (int d = 0; d < 4; ++d) { const int j = SpreadGo(o, q[m], d == 0 ? 1 : d == 1 ? -1 : 0, d == 2 ? 1 : d == 3 ? -1 : 0); if (j >= 0 && !seen[j]) { seen[j] = 1; q.push_back(j); } } if ((int)q.size() < n) { ++lost; break; } }
            for (int more = 0; more < 2; ++more) { auto w = v; auto was = o; if (more) { w.push_back({.42f, .45f, 1100, 760, 0, true, false, 0, 0, 1}); } else { if (n < 2) continue; w.pop_back(); was.pop_back(); } auto f = w; for (size_t i = 0; i < was.size(); ++i) if (w[i].home) { w[i].held = true; w[i].x = was[i].x; w[i].y = was[i].y; w[i].k = was[i].w / w[i].w; } std::vector<SpreadBox> p, q; if (!Spread(w, kRoom, p) || !Spread(f, kRoom, q)) continue; if (!Good(w, p)) ++wrongHeld; ++held; double s = 0, z = 0; for (size_t i = 0; i < was.size(); ++i) { s += std::hypot(p[i].x - was[i].x, p[i].y - was[i].y); z += std::hypot(q[i].x - was[i].x, q[i].y - was[i].y); } step += s / was.size(); fresh += z / was.size(); } }
        printf("%s: %2d windows, %d desktops: %d wrong, %d with a window out of reach; one more or less: %d of %d wrong, the others move %.0f px (%.0f afresh); in rows instead %d; %.2f ms, at most %.2f\n", wrong + lost + wrongHeld ? "FAIL" : "ok  ", n, R, wrong, lost, wrongHeld, held, held ? step / held : 0, held ? fresh / held : 0, rows, sum / R, most); bad += wrong + lost + wrongHeld; }
    printf("%d failed\n", bad); return bad != 0;
}
