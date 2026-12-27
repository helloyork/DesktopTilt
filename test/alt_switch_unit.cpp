#include "../src/alt_switch.h"
#include <cassert>
#include <iostream>
using namespace alt_switch;
static void check(Result r, bool swallow, Action a, int dir = 1) { assert(r.swallow == swallow && r.action == a && (a == Action::None || a == Action::Cancel || a == Action::Commit || r.direction == dir)); }
int main() {
    Gesture g;
    check(g.event(Key::Tab,true,true,false,false,false),false,Action::None); // disabled/native
    check(g.event(Key::Tab,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,true,true),false,Action::None); // Ctrl+Alt / AltGr
    check(g.event(Key::Tab,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    assert(g.busy());
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Step); // auto-repeat
    check(g.event(Key::Tab,true,true,true,false,true),true,Action::Step,-1);
    check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::Tab,true,true,true,false,true),true,Action::Step,-1);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::Commit);
    check(g.event(Key::Tab,false,false,false,false,true),true,Action::None);
    assert(!g.busy());
    check(g.event(Key::Tab,true,true,true,false,true),true,Action::Begin,-1);
    check(g.event(Key::Tab,false,true,true,false,true),true,Action::None);
    check(g.event(Key::Escape,true,true,false,false,true),true,Action::Cancel);
    check(g.event(Key::Escape,false,true,false,false,true),true,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::None);
    check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    g.rejected_begin(); check(g.event(Key::Tab,false,true,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    g.abort();check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    check(g.event(Key::ConflictingModifier,true,true,false,true,true),false,Action::Cancel);
    check(g.event(Key::Tab,false,true,false,true,true),true,Action::None);
    check(g.event(Key::Tab,true,true,false,true,true),false,Action::None);
    check(g.event(Key::Tab,false,true,false,true,true),false,Action::None);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::None);
    // An owned Tab may be physically released after Alt. No auto-repeat
    // may become a new gesture, even if Alt is pressed again in between.
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::Commit);
    g.fresh_alt();
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::None);
    check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::Commit);
    // Escape cancellation likewise keeps ownership until actual key-up.
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::Escape,true,true,false,false,true),true,Action::Cancel);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::None);
    g.fresh_alt();
    check(g.event(Key::Escape,false,true,false,false,true),true,Action::None);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Left,true,false,false,false,true),false,Action::None);
    check(g.event(Key::Left,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    check(g.event(Key::Tab,false,true,false,false,true),true,Action::None);
    check(g.event(Key::Left,true,false,false,false,true),true,Action::Horizontal,-1);
    check(g.event(Key::Left,true,false,false,false,true),true,Action::Horizontal,-1);
    check(g.event(Key::Down,true,false,false,false,true),true,Action::Vertical,1);
    check(g.event(Key::Enter,true,false,false,false,true),true,Action::Commit);
    check(g.event(Key::Enter,true,false,false,false,true),true,Action::None);
    check(g.event(Key::LastAltUp,false,false,false,false,true),false,Action::None);
    check(g.event(Key::Left,false,false,false,false,true),true,Action::None);
    check(g.event(Key::Down,false,false,false,false,true),true,Action::None);
    check(g.event(Key::Enter,false,false,false,false,true),true,Action::None);
    check(g.event(Key::Space,true,false,false,false,true),false,Action::None);
    // Input already belonging to a native application stays native through repeats and key-up.
    for (Key k : {Key::Escape, Key::Left, Key::Right, Key::Up, Key::Down, Key::Enter, Key::Space}) {
        Gesture h;
        check(h.event(k,true,false,false,false,true),false,Action::None);
        check(h.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
        check(h.event(Key::Tab,false,true,false,false,true),true,Action::None);
        check(h.event(k,true,true,false,false,true),false,Action::None);
        check(h.event(k,false,true,false,false,true),false,Action::None);
        check(h.event(Key::LastAltUp,false,false,false,false,true),false,Action::Commit);
    }
    Gesture t;
    check(t.event(Key::Tab,true,false,false,false,true),false,Action::None);
    t.fresh_alt();
    check(t.event(Key::Tab,true,true,false,false,true),false,Action::None);
    check(t.event(Key::Tab,false,true,false,false,true),false,Action::None);
    check(t.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    t.rejected_begin();
    check(t.event(Key::Tab,true,true,false,false,true),false,Action::None);
    check(t.event(Key::Tab,false,true,false,false,true),false,Action::None);
    check(t.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    check(t.event(Key::LastAltUp,false,false,false,false,true),false,Action::Commit);
    check(t.event(Key::Tab,false,false,false,false,true),true,Action::None);
    std::cout << "alt-switch gesture tests passed\n";
}
