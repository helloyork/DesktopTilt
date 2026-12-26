// Alt+Tab's layout and transition math, independent of Win32 and the renderer.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace alt_layout {
struct Cell { float x, y, w; };
struct Layout {
    std::vector<Cell> cells;
    std::vector<int> counts;
    float height = 0, top = 0, bottom = 0, scroll = 0;
};

// Equal-height previews, balanced by count (not a greedy width fill). A wider
// or narrower monitor, or very mixed window shapes, can prefer another number
// of rows if the extra preview area is significant. Row order never changes.
inline Layout arrange(const std::vector<float>& aspect, float width, float height, float scale, float label) {
    Layout out;
    const int n = int(aspect.size());
    if (!n) return out;
    const float gap = 28 * scale, marginX = std::min(72 * scale, width * .08f);
    const float marginY = std::min(64 * scale, height * .08f), aw = width - 2 * marginX, ah = height - 2 * marginY;
    const float maxHeight = height * .44f;
    out.top = -ah * .5f; out.bottom = ah * .5f;
    std::vector<float> sums(n + 1, 0);
    for (int i = 0; i < n; ++i) sums[i + 1] = sums[i] + aspect[i];
    auto count = [=](int rows, int r) { return n / rows + (r < n % rows ? 1 : 0); };
    auto wide = [&](int rows) {
        float fit = maxHeight; int i = 0;
        for (int r = 0; r < rows; ++r) {
            const int k = count(rows, r);
            fit = std::min(fit, (aw - (k - 1) * gap) / (sums[i + k] - sums[i]));
            i += k;
        }
        return fit;
    };
    // Any multi-row candidate should not leave a lone card on the final row.
    // One card per row is still useful on a portrait monitor.
    auto valid = [=](int rows) {
        if (n <= 3 && width >= height * 1.3f) return rows == 1;
        return rows == 1 || (rows == n && (width < height * 1.3f || n == 1)) || n / rows >= 2;
    };
    const int preferred = n <= 3 ? 1 : n <= 8 ? 2 : int(std::ceil(std::sqrt(n * .55f)));
    int rows = 1; float best = -1, h = 0;
    for (int r = 1; r <= n; ++r) {
        if (!valid(r)) continue;
        const float fit = std::min(wide(r), (ah - (r - 1) * gap) / r - label);
        const float score = fit * (r == preferred ? 1.34f : 1.f);
        if (score > best) { best = score; h = fit; rows = r; }
    }
    // For a very large list, preserve usable thumbnails and scroll rather
    // than squeezing all of them into one screen.
    const float least = std::min(150 * scale, maxHeight);
    if (h < least) for (int r = 1; r <= n; ++r) {
        if (!valid(r)) continue;
        const float fit = wide(r);
        if (fit >= least || r == n) { rows = r; h = std::min(fit, least); break; }
    }
    h = std::max(h, 1.f);
    const float total = rows * (h + label) + (rows - 1) * gap;
    const float y0 = out.top + std::max(0.f, (ah - total) * .5f);
    out.height = h; out.scroll = std::max(0.f, total - ah);
    int i = 0;
    for (int r = 0; r < rows; ++r) {
        const int k = count(rows, r); out.counts.push_back(k);
        const float rowWidth = (sums[i + k] - sums[i]) * h + (k - 1) * gap;
        float x = -rowWidth * .5f;
        for (int j = 0; j < k; ++j, ++i) {
            const float w = h * aspect[i];
            out.cells.push_back({x + w * .5f, y0 + r * (h + label + gap) + label + h * .5f, w});
            x += w + gap;
        }
    }
    return out;
}

constexpr float EnterMs = 120, ExitMs = 90, SelectMs = 70, ReflowMs = 150;
// Progress is linear in time, and converted to the soft, monotonic visual
// curve separately, keeping a reversal continuous without any spring bounce.
inline float advance(float progress, bool leaving, float dt) {
    const float duration = leaving ? ExitMs : EnterMs;
    return std::clamp(progress + (leaving ? -1.f : 1.f) * dt * 1000 / duration, 0.f, 1.f);
}
inline float ease(float progress) {
    const float t = std::clamp(progress, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
inline float previewScale(float eased) { return .96f + .04f * eased; }
inline float previewOffset(float eased, float scale) { return (1 - eased) * 14 * scale; }
}
