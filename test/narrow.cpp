// Checks src\narrow.h by itself: on every shape of screen from a turned 21:9 one up, the parts of the tilt layout are inside the screen and
// do not lie over one another, and from 5:4 on every value is the one in the settings, to the last bit. Prints what fails. Shows nothing.
#include "../src/narrow.h"
#include <cstdio>
#include <cstring>
#include <utility>
static int g_bad = 0;
static void Check(bool ok, const char* what, float U, float a, float b) { if (!ok) { ++g_bad; if (g_bad <= 30) printf("FAIL: %s, %.0f wide: %.1f, %.1f\n", what, U, a, b); } }
static const Places kSet{1.15f, .66f, .39f, 12, 440, .872f, 1200, 20, 180, .743f, .885f, 224};   // as shipped
static constexpr int kMost = 16;   // desktops, as kMaxDesks
static float TileW(const Places& p, float U, int n, float gap = 28) { return p.Tile(U, n, n < kMost, gap); }
int main() {
    for (const auto& r : {std::pair{1280, 1024}, {1920, 1536}, {2560, 2048}, {1920, 1200}, {2560, 1600}, {1024, 768}, {1920, 1080}, {2560, 1440}, {3440, 1440}}) { const float S = r.second / 1440.f; Check(r.first / S >= Places::kWide, "a screen of an ordinary shape counts as wide", r.first / S, (float)r.first, (float)r.second); }

    for (const Places& set : {kSet, [] { Places p = kSet; p.colW = 700; p.pinW = 300; p.aS = .9f; p.colYaw = 45; p.aYaw = -20; p.rowW = 500; return p; }(), [] { Places p = kSet; p.colW = 200; p.pinW = 100; p.aS = .3f; p.colYaw = -20; p.colH = 600; return p; }()})
    for (float U = 600; U < 3440; U += 1) for (const float roof : {0.f, 92.f}) {
        Places p = set; p.Fit(U, roof);
        if (U >= Places::kWide) { for (int n = 1; n <= kMost; ++n) { const bool plus = n < kMost; const float w = std::max(24.f, std::min(set.rowW, (1900 - 28.f * (plus ? n + 1 : n - 1) - (plus ? 112 : 0)) / n)); Check(TileW(p, U, n) == w && p.Gap(U, n, plus, 28) == 28 && p.Name(U, n, plus, 28) == w, "the row as it always was", U, TileW(p, U, n), w); }
            Places q = set; q.rowX = q.aX; Check(!memcmp(&p, &q, sizeof p), "a wide screen is laid out as set", U, p.aX, q.aX); continue; }
        const float half = U / 2; auto col = [&](float q) { return p.Seen(U, (p.colX - .5f) * U, -p.colYaw, q); }; auto pin = [&](float q) { return p.Seen(U, (p.pinX - .5f) * U, -p.colYaw, q); };
        auto desk = [&](float q) { const float k = 1 / p.aS, a = Places::Rad(p.aYaw); return ((p.aX - .5f) * U * k + q * std::cos(a)) / (k + q * std::sin(a) / (p.eye * U)); };
        Check(col(p.colW / 2) <= half - 14, "the column ends inside the screen", U, col(p.colW / 2), half); Check(pin(-p.pinW / 2) >= -half, "the pinned column too", U, pin(-p.pinW / 2), -half); Check(pin(p.pinW / 2) < col(-p.colW / 2), "and it is beside the other", U, pin(p.pinW / 2), col(-p.colW / 2));
        Check(desk(-half) >= -half + 14, "the desktop begins inside the screen", U, desk(-half), -half); Check(desk(half) < col(-p.colW / 2), "and ends before the column", U, desk(half), col(-p.colW / 2)); Check(p.aS > .2f, "it is not too small", U, p.aS, .2f);
        Check(p.fan <= 0 || col(-p.fan - p.colW / 2) >= -half, "a stack spreads out inside the screen", U, col(-p.fan - p.colW / 2), -half);
        const float near_ = 1 - p.colW * .5f * std::fabs(std::sin(Places::Rad(p.colYaw))) / (p.eye * U), top = 720 + ((p.colY - .5f) * 1440 - p.colH / 2) / near_, end = 720 + ((p.colY - .5f) * 1440 + p.colH / 2) / near_;
        Check(top >= roof - 1, "the columns are below the search", U, top, roof); const float rowTop = p.rowY * 1440 - p.rowW * 720 / U; Check(end < rowTop - 40, "and above the desktops", U, end, rowTop);
        for (int n = 1; n <= kMost; ++n) for (const float gap : {28.f, 0.f, 200.f}) { const float w = TileW(p, U, n, gap), g = p.Gap(U, n, n < kMost, gap), h = w * 1440 / U, right = (p.rowX - .5f) * U + n * w / 2 + (n - 1) * g / 2 + (n < kMost ? g + 56 : 0), close = 1 - (h / 2) * std::sin(Places::Rad(14)) / (p.eye * U);
            Check(right / close <= half, "the row of desktops is inside the screen", U, right / close, half); Check(p.rowY * 1440 + (h / 2 + 36) / close <= 1440, "with the names under it", U, h, w); Check(w >= (n <= 8 ? 40 : 30) || U < (n <= 8 ? 700 : 810), "the desktops can be seen", U, w, (float)n); }
    }
    for (const float U : {810.f, 900.f, 1080.f, 603.f}) { Places p = kSet; p.Fit(U, 0); printf("%4.0f wide: column %.0f at %.3f, %.0f high at %.3f; pinned %.0f at %.3f; desktop %.3f at %.3f; tiles %.0f / %.0f / %.0f / %.0f, name %.0f; stack %.0f\n", U, p.colW, p.colX, p.colH, p.colY, p.pinW, p.pinX, p.aS, p.aX, TileW(p, U, 1), TileW(p, U, 4), TileW(p, U, 8), TileW(p, U, kMost), p.Name(U, 8, true, 28), p.fan); }
    printf("%d failed\n", g_bad); return g_bad != 0;
}
