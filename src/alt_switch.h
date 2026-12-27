// Optional Alt+Tab gesture. Kept independent of Win32 for deterministic regression tests.
#pragma once
#include <utility>

namespace alt_switch {
enum class Key { Other, Tab, Escape, LastAltUp, ConflictingModifier, Left, Right, Up, Down, Enter, Space };
enum class Action { None, Begin, Step, Commit, Cancel, Horizontal, Vertical };
struct Result { bool swallow = false; Action action = Action::None; int direction = 1; };

class Gesture {
    enum class Phase { Idle, Switching, Cancelled };
    Phase phase_ = Phase::Idle;
    bool tab_ = false, esc_ = false, nav_[6]{}; // keys taken by us, even if Alt is released first
public:
    bool busy() const { return phase_ != Phase::Idle; }
    void rejected_begin() { fresh_alt(); tab_ = false; }
    void fresh_alt() { phase_ = Phase::Idle; }
    void abort() { if (phase_ == Phase::Switching) phase_ = Phase::Cancelled; }

    Result event(Key k, bool down, bool alt, bool shift, bool conflict, bool available) {
        const int dir = shift ? -1 : 1;
        if (k == Key::LastAltUp) return {false, std::exchange(phase_, Phase::Idle) == Phase::Switching ? Action::Commit : Action::None, dir};
        if (k == Key::ConflictingModifier && down && phase_ == Phase::Switching) { abort(); return {false, Action::Cancel, dir}; }
        if (k >= Key::Left && k <= Key::Space) {
            bool& held = nav_[int(k) - int(Key::Left)];
            if (!down) return {std::exchange(held, false), Action::None, dir};
            if (phase_ != Phase::Switching) return {held, Action::None, dir};
            held = true;
            if (k == Key::Enter || k == Key::Space) { abort(); return {true, Action::Commit, dir}; }
            return {true, k == Key::Left || k == Key::Right ? Action::Horizontal : Action::Vertical, k == Key::Left || k == Key::Up ? -1 : 1};
        }
        if (k != Key::Tab && k != Key::Escape) return {};
        bool& held = k == Key::Tab ? tab_ : esc_;
        if (!down) return {std::exchange(held, false), Action::None, dir};
        if (held) return {true, k == Key::Tab && phase_ == Phase::Switching && alt && !conflict ? Action::Step : Action::None, dir};
        if (k == Key::Escape) {
            if (phase_ != Phase::Switching) return {};
            abort(); held = true; return {true, Action::Cancel, dir};
        }
        if (!alt || conflict || (!busy() && !available)) return {};
        held = true;
        if (phase_ == Phase::Cancelled) return {true, Action::None, dir};
        return {true, std::exchange(phase_, Phase::Switching) == Phase::Switching ? Action::Step : Action::Begin, dir};
    }
};

} // namespace alt_switch
