// Where the parts of the tilt layout are, and how they are fitted into a screen that is taller than it is wide, such as a monitor
// on its side. Lengths are in pixels of a screen 1440 high, whatever the real one has; places (aX, colX, ...) are shares of the screen.
// No Win32 and no renderer: test/narrow.cpp checks it.
#pragma once
#include <algorithm>
#include <cmath>

struct Places {
    static constexpr float kWide = 1799;   // 5:4 at a height of 1440, less what rounding takes from it on some screens. From here on there is room for all of it, and nothing is changed
    float eye, aS, aX, aYaw, colW, colX, colH, colYaw, pinW, pinX, rowY, rowW;   // as in the settings file
    float colY = .5f, rowX = 0, rowSpan = 1900, fan = 1300;   // the middle of the columns and of the row, how wide the row may be, and how far a stack is spread out
    static float Rad(float deg) { return deg * 3.14159265f / 180; }
    // Where a point of a plane is seen, from the middle of the screen: the plane's middle is at x, it is turned by yaw, the point is q from it.
    float Seen(float U, float x, float yaw, float q) const { return (x + q * std::cos(Rad(yaw))) / (1 + q * std::sin(Rad(yaw)) / (eye * U)); }
    // The row with n desktops, and with the button that adds one (kPlus wide) if plus: the gap between two, how wide one is, and what its
    // name may take. On a narrow screen they first move together, then they get smaller, and a name reaches into the gap.
    static constexpr float kPlus = 112;
    float Gap(float U, int n, bool plus, float gap) const { return U >= kWide ? gap : std::clamp((rowSpan - (plus ? kPlus : 0) - n * rowW) / std::max(1, plus ? n + 1 : n - 1), std::min(.012f * U, gap), gap); }
    float Tile(float U, int n, bool plus, float gap) const { return std::max(24.f, std::min(rowW, (rowSpan - Gap(U, n, plus, gap) * (plus ? n + 1 : n - 1) - (plus ? kPlus : 0)) / n)); }
    float Name(float U, int n, bool plus, float gap) const { return Tile(U, n, plus, gap) + (U >= kWide ? 0 : std::max(0.f, Gap(U, n, plus, gap) - 4)); }
    // U: how wide the screen is. roof: what is kept free at the top. The settings are the most that anything gets.
    void Fit(float U, float roof) {
        rowX = aX; if (U >= kWide) return;
        const float D = eye * U, edge = U * .5f - 16;
        // The desktops: over the whole width, and not so high, in the shape of this screen, that they reach out of it
        rowX = .5f; rowSpan = U - 32; rowW = std::min(rowW, 200 * U / 1440);
        // The column, at the right. Its outer edge comes closer to the eye, and a card under the mouse is a little larger and has a ring
        colW = std::min(colW, U * .36f); const float h = colW * .511f + 7, co = std::cos(Rad(colYaw)), si = std::sin(Rad(-colYaw)) / D;
        const float x = std::min((colX - .5f) * U, edge * (1 + h * si) - h * co), left = Seen(U, x, -colYaw, -h); colX = .5f + x / U;
        // It ends above the desktops, which are under it here. All that is said in lengths on the screen is smaller on the plane, where that comes closer
        const float top = std::max((1440 - colH) * .5f, roof), bottom = std::max(top + 300, std::min(1440 - top, rowY * 1440 - rowW * 720 / U - 56)), close = 1 - h * std::fabs(si);
        colH = (bottom - top) * close; colY = .5f + ((top + bottom) * .5f - 720) * close / 1440;
        fan = std::max(0.f, (x + edge) / (co + edge * si) - colW * .5f);
        // The pinned ones beside it, over the desktop
        pinW = std::min(pinW, U * .17f); const float p = pinW * .511f + 5; pinX = .5f + std::max(std::min((pinX - .5f) * U, (left - 6) * (1 + p * si) - p * co), 5 - U * .5f + p) / U;
        // The desktop, in what is left: k is how far back it has to be for both edges to be in there
        const float l = -edge, r = left - 12, e = U * .5f * std::sin(Rad(aYaw)) / D, c = U * .5f * std::cos(Rad(aYaw)), k = std::max(1 / aS, (2 * c - e * (l + r)) / std::max(r - l, 60.f));
        aX = .5f + std::clamp((aX - .5f) * U, (l * (k - e) + c) / k, std::max((l * (k - e) + c) / k, (r * (k + e) - c) / k)) / U; aS = 1 / k;
    }
};
