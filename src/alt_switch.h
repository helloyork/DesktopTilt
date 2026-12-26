// Optional Alt+Tab gesture. Kept independent of Win32 for deterministic regression tests.
#pragma once
#include <algorithm>

namespace alt_switch {
enum class Key { Other, Tab, Escape, LastAltUp, ConflictingModifier };
enum class Action { None, Begin, Step, Commit, Cancel };
struct Result { bool swallow = false; Action action = Action::None; int direction = 1; };

class Gesture {
    bool active_ = false, drain_ = false, tab_ = false, esc_ = false;
public:
    bool active() const { return active_; }
    bool busy() const { return active_ || drain_; }
    void rejected_begin() { active_ = drain_ = tab_ = false; }
    // Preserve ownership of a still-held Tab or Esc across Alt release.
    void fresh_alt() { active_ = drain_ = false; }
    void abort() { if (active_) { active_ = false; drain_ = true; } }
    Result event(Key k, bool down, bool alt, bool shift, bool conflict, bool available) {
        const int dir = shift ? -1 : 1;
        if (k == Key::LastAltUp) {
            const Action action = active_ ? Action::Commit : Action::None;
            fresh_alt(); return {false, action, dir};
        }
        if (k == Key::ConflictingModifier && down && active_) {
            abort(); return {false, Action::Cancel, dir};
        }
        if (k == Key::Escape) {
            if (!down) { const bool owned = esc_; esc_ = false; return {owned, Action::None, dir}; }
            if (esc_) return {true, Action::None, dir};
            if (active_) { abort(); esc_ = true; return {true, Action::Cancel, dir}; }
            return {};
        }
        if (k != Key::Tab) return {};
        if (!down) { const bool owned = tab_; tab_ = false; return {owned, Action::None, dir}; }
        if (tab_) return {true, Action::None, dir}; // not a new press on auto-repeat
        if (!alt || conflict) return {};
        if (drain_) { tab_ = true; return {true, Action::None, dir}; }
        if (active_) { tab_ = true; return {true, Action::Step, dir}; }
        if (!available) return {};
        active_ = tab_ = true; return {true, Action::Begin, dir};
    }
};

// Select the next window from an ordered, current snapshot. With no current
// window in the list, forward starts at first, reverse at last.
inline int cycle(int n, int selected, int origin, int direction, int oldIndex = -1) {
    if (n <= 0) return -1;
    if (selected >= 0 && selected < n) return (selected + (direction < 0 ? n - 1 : 1)) % n;
    if (oldIndex >= 0) return std::clamp(oldIndex - (direction < 0 ? 1 : 0), 0, n - 1);
    if (origin >= 0 && origin < n) return (origin + (direction < 0 ? n - 1 : 1)) % n;
    return direction < 0 ? n - 1 : 0;
}
} // namespace alt_switch
