#include "../src/alt_switch.h"
#include <cassert>
#include <iostream>
using namespace alt_switch;
static void check(Result r, bool swallow, Action a, int dir = 1) { assert(r.swallow == swallow && r.action == a && (a == Action::None || a == Action::Cancel || a == Action::Commit || r.direction == dir)); }
int main() {
    Gesture g;
    check(g.event(Key::Tab,true,true,false,false,false),false,Action::None); // disabled/native
    check(g.event(Key::Tab,true,true,false,true,true),false,Action::None); // Ctrl+Alt / AltGr
    check(g.event(Key::Tab,true,false,false,false,true),false,Action::None);
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::Begin);
    assert(g.busy());
    check(g.event(Key::Tab,true,true,false,false,true),true,Action::None);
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
    for(int n=1;n<200;++n) for(int i=0;i<n;++i) {
        assert(cycle(n,-1,i,1)==(i+1)%n); assert(cycle(n,-1,i,-1)==(i+n-1)%n);
        assert(cycle(n,i,-1,1)==(i+1)%n); assert(cycle(n,i,-1,-1)==(i+n-1)%n);
        assert(cycle(n,-1,-1,1,i)==i); assert(cycle(n,-1,-1,-1,i)==std::max(0,i-1));
    }
    assert(cycle(0,-1,-1,1)==-1);
    assert(cycle(5,-1,-1,1)==0 && cycle(5,-1,-1,-1)==4);
    std::cout << "alt-switch gesture and cycle tests passed\n";
}
