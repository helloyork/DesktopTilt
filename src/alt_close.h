#pragma once
// Pointer actions refer to the last presented geometry, not an enumerated index.
// An ambiguous/changed card is never a close target.
namespace alt_close {
constexpr float TitleHeight = 48.f, HitHalf = 20.f, Margin = 4.f;
struct Rect {
    float left = 0, top = 0, right = 0, bottom = 0;
    bool contains(float x, float y) const {
        return x >= left && x < right && y >= top && y < bottom;
    }
    bool nearRect(const Rect& b) const {
        auto nearValue = [](float a, float b) { return a - b <= 2 && b - a <= 2; };
        return nearValue(left,b.left) && nearValue(top,b.top) && nearValue(right,b.right) && nearValue(bottom,b.bottom);
    }
};
template<class Id> struct Target {
    Id id{};
    Rect area{};
    unsigned long long view = 0;
    int button = 0; // 1 close glyph; 2 middle-button card
    explicit operator bool() const { return button != 0; }
    bool same(const Target& b) const {
        return *this && b && id == b.id && view == b.view && button == b.button && area.nearRect(b.area);
    }
};
// After a close, the pointer must actually move to arm another destructive click.
inline bool repositioned(float oldX, float oldY, float x, float y, float threshold) {
    const float dx = x-oldX, dy = y-oldY;
    return x >= 0 && y >= 0 && dx*dx + dy*dy > threshold*threshold;
}
inline int survivor(int n, int selected, int removed) {
    // Indices in the original list, -1 when none survives.
    if (n <= 1 || removed < 0 || removed >= n) return -1;
    if (selected >= 0 && selected < n && selected != removed) return selected;
    return removed + 1 < n ? removed + 1 : removed - 1;
}
}
