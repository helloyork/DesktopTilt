// Optional Alt+Tab gesture. Kept independent of Win32 for deterministic regression tests.
#pragma once
#include <utility>

namespace alt_switch {
enum class Key { Other, LastAltUp, ConflictingModifier, Tab, Escape, Left, Right, Up, Down, Enter, Space };
enum class Action { None, Begin, Step, Commit, Cancel, Horizontal, Vertical };
struct Result { bool swallow = false; Action action = Action::None; int direction = 1; };

class Gesture {
    enum class Phase { Idle, Switching, Cancelled };
    Phase phase_ = Phase::Idle;
    enum class Held { Up, Passed, Taken };
    Held keys_[8]{}; // keep the original key-down's owner until the matching key-up
public:
    bool busy() const { return phase_ != Phase::Idle; }
    void rejected_begin() { fresh_alt(); keys_[0] = Held::Passed; }
    void fresh_alt() { phase_ = Phase::Idle; }
    void abort() { if (phase_ == Phase::Switching) phase_ = Phase::Cancelled; }

    Result event(Key k, bool down, bool alt, bool shift, bool conflict, bool available) {
        const int dir = shift ? -1 : 1;
        if (k == Key::LastAltUp) return {false, std::exchange(phase_, Phase::Idle) == Phase::Switching ? Action::Commit : Action::None, dir};
        if (k == Key::ConflictingModifier && down && phase_ == Phase::Switching) { abort(); return {false, Action::Cancel, dir}; }
        if (k < Key::Tab || k > Key::Space) return {};
        Held& key = keys_[int(k) - int(Key::Tab)];
        if (!down) return {std::exchange(key, Held::Up) == Held::Taken, Action::None, dir};
        if (key == Held::Passed) return {};
        const bool repeat = key == Held::Taken;
        if (!repeat) {
            const bool take = k == Key::Tab ? alt && !conflict && (busy() || available) : phase_ == Phase::Switching;
            key = take ? Held::Taken : Held::Passed;
            if (!take) return {};
        }
        if (k == Key::Tab) {
            if (phase_ == Phase::Cancelled || (repeat && (phase_ != Phase::Switching || !alt || conflict))) return {true, Action::None, dir};
            return {true, std::exchange(phase_, Phase::Switching) == Phase::Switching ? Action::Step : Action::Begin, dir};
        }
        if (phase_ != Phase::Switching) return {true, Action::None, dir};
        if (k == Key::Escape) { abort(); return {true, Action::Cancel, dir}; }
        if (k == Key::Enter || k == Key::Space) { abort(); return {true, Action::Commit, dir}; }
        return {true, k == Key::Left || k == Key::Right ? Action::Horizontal : Action::Vertical, k == Key::Left || k == Key::Up ? -1 : 1};
    }
};

} // namespace alt_switch
