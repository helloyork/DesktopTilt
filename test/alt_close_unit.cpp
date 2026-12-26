#include "../src/alt_close.h"
#include <cassert>
#include <initializer_list>
#include <random>
#include <iostream>
struct Id {
    int h = 0, p = 0, t = 0;
    bool operator==(const Id& b) const { return h == b.h && p == b.p && t == b.t; }
};
int main() {
    using Target = alt_close::Target<Id>;
    // The larger click target fits wholly in its own title strip.
    for (float scale : {.5f,1.f,1.5f,2.f}) {
        const float h = alt_close::HitHalf * scale;
        const float inset = (alt_close::HitHalf + alt_close::Margin) * scale;
        const float title = alt_close::TitleHeight * scale;
        assert(2*h < title && inset > h);
        assert(title/2 >= h && title/2+h < title);
        assert(h*2 >= 40*scale);
    }
    const Target a{{1, 2, 3}, {10,20,30,40}, 4, 1};
    assert(a.area.contains(10,20) && !a.area.contains(30,40));
    assert(a.same(a));
    for (const Target b : {Target{}, Target{{1,99,3},a.area,4,1}, Target{{1,2,7},a.area,4,1},
            Target{{9,2,3},a.area,4,1}, Target{a.id,a.area,5,1}, Target{a.id,a.area,4,2},
            Target{a.id,{15,20,35,40},4,1}})
        assert(!a.same(b));
    const Target moved{a.id,{11,20,31,40},4,1};
    assert(a.same(moved));
    assert(alt_close::survivor(3,0,1)==0);
    assert(alt_close::survivor(3,2,1)==2);
    assert(alt_close::survivor(3,1,1)==2);
    assert(alt_close::survivor(3,2,2)==1);
    assert(alt_close::survivor(1,0,0)==-1);
    assert(alt_close::survivor(2,0,-1)==-1);
    // The same click location remains disarmed despite a reflow or delay.
    assert(!alt_close::repositioned(100,200,100,200,6));
    assert(!alt_close::repositioned(100,200,104,203,6));
    assert(!alt_close::repositioned(100,200,-1,-1,6));
    assert(alt_close::repositioned(100,200,107,200,6));

    std::mt19937 rng(4317);
    for (int i = 0; i < 100000; ++i) {
        const int n = int(rng() % 81), sel = int(rng() % (n+2)) - 1, gone = int(rng() % (n+2)) - 1;
        const int next = alt_close::survivor(n, sel, gone);
        if (n <= 1 || gone < 0 || gone >= n) assert(next == -1);
        else {
            assert(next >= 0 && next < n && next != gone);
            if (sel >= 0 && sel < n && sel != gone) assert(next == sel);
            else assert(next == gone + 1 || next == gone - 1);
        }
        const float x = float(rng() % 1000), y = float(rng() % 1000);
        const Target down{{int(rng()%50)+1, int(rng()%100)+1, int(rng()%100)+1},
                          {x, y, x+100, y+100}, unsigned(rng() % 500)+1, int(rng()%2)+1};
        Target up=down;
        switch (rng()%5) {
            case 0: ++up.id.p; break;
            case 1: ++up.id.h; break;
            case 2: ++up.view; break;
            case 3: up.button = 3-up.button; break;
            case 4: up.area.left += 3; break;
        }
        assert(!down.same(up));
        assert(down.same(down));
        const float delta = float(rng()%7);
        assert(!alt_close::repositioned(x,y,x+delta,y,6));
        assert(alt_close::repositioned(x,y,x+7,y,6));
    }
    std::cout << "alt close: 100,000 randomized identity, button, view, geometry and survivor assertions passed\n";

}
