// g++ -std=c++17 -O2 test/alt_layout_unit.cpp -o /tmp/alt_layout_unit && /tmp/alt_layout_unit
#include "../src/alt_layout.h"
#include "../src/alt_close.h"
#include <cassert>
#include <iostream>
#include <numeric>

using namespace alt_layout;
static bool near(float a, float b, float tol = .02f) { return std::fabs(a - b) <= tol; }

static Layout verify(const std::vector<float>& shape, float w, float h) {
    const float s = h / 1440, label = alt_close::TitleHeight * s;
    auto p = arrange(shape, w, h, s, label);
    assert(p.cells.size() == shape.size());
    assert(std::accumulate(p.counts.begin(), p.counts.end(), 0) == int(shape.size()));
    if (shape.empty()) return p;
    assert(p.height > 0 && p.scroll >= 0 && p.bottom >= p.top);
    int i = 0; float lastY = 0;
    for (size_t r = 0; r < p.counts.size(); ++r) {
        const int k = p.counts[r];
        assert(k > 0);
        const float left = p.cells[i].x - p.cells[i].w / 2, y = p.cells[i].y;
        if (r) {
            assert(p.counts[r-1] >= k && p.counts[r-1] - k <= 1);
            assert(near(y - lastY, p.height + label + 28*s));
        }
        assert(y - p.height/2 - label >= p.top - .02f);
        assert(y + p.height/2 <= p.bottom + p.scroll + .02f);
        for (int j = 0; j < k; ++j) {
            const auto c = p.cells[i];
            assert(std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.w));
            assert(near(c.y, y) && near(c.w, shape[i]*p.height));
            assert(c.x - c.w/2 >= -w/2 - .02f && c.x+c.w/2 <= w/2+.02f);
            if (j) assert(near(c.x-c.w/2 - (p.cells[i-1].x+p.cells[i-1].w/2), 28*s));
            ++i;
        }
        const float right = p.cells[i-1].x+p.cells[i-1].w/2;
        assert(near(-left, right)); // every row centred, including last
        lastY = y;
    }
    if (!p.scroll) assert(near(-(p.cells.front().y-p.height/2-label), p.cells.back().y+p.height/2));
    return p;
}
int main() {
    const std::vector<std::vector<int>> expected = {{}, {1}, {2}, {3}, {2,2}, {3,2}, {3,3}, {4,3}, {4,4}};
    for (int n=0;n<=8;++n) {
        auto p=verify(std::vector<float>(n,16.f/9),2560,1440);
        assert(p.counts == expected[n]);
        assert(p.scroll == 0);
        if (n) assert(p.height >= 200);
    }
    // Portrait, 4:3, ultrawide, 16:9 at other DPI/resolution; many cards,
    // mixed shapes and minimized-window placeholders. Verify geometry/order.
    for (const auto w : {900.f,1920.f,2560.f,3440.f,5120.f}) for (int n=1;n<=80;++n) {
        std::vector<float> a(n);
        for (int i=0;i<n;++i) a[i] = .3f + ((i * 17 + n * 29) % 32) * .1f;
        verify(a,w,1440);
    }
    auto portrait=verify(std::vector<float>(3,16.f/9),900,1440);
    assert(portrait.counts.size()>1);
    auto ultra=verify(std::vector<float>(7,16.f/9),5120,1440);
    assert(ultra.height > verify(std::vector<float>(7,16.f/9),2560,1440).height);
    // The visual progress is monotonic, finite, independent of dt, and
    // reversible without jumps or brightness overshoot.
    for (float dt : {.005f,.01f,.01667f,.03333f}) {
        float x=0, old=0;
        for (float t=0;t<.12f+dt;t+=dt) { x=advance(x,false,dt); assert(ease(x)>=old); old=ease(x); }
        assert(x==1);
        for (float t=0;t<.09f+dt;t+=dt) { x=advance(x,true,dt); assert(ease(x)<=old); old=ease(x); }
        assert(x==0);
    }
    assert(near(advance(0,false,.06f),.5f));
    assert(near(advance(1,true,.045f),.5f));
    float p=advance(0,false,.06f);
    assert(near(ease(p),.5f));
    assert(near(ease(advance(p,true,0)),ease(p)));
    assert(near(previewScale(ease(0)),.96f) && near(previewScale(1),1));
    assert(near(previewOffset(ease(0),1),14) && near(previewOffset(1,1),0));
    std::cout << "alt layout and motion: passed\n";
}
