// Dragging a window onto another desktop: its card is taken with the left mouse button, follows the mouse, gets smaller on the
// way to the row of desktops, and lands on one of them where the window lies there; then the window is moved. Anywhere else, or
// with Esc, the right button or Win, it goes back to its place, which is kept until then. All of this is the render thread's; the
// worker only hands Card::carry on when it makes a card anew, and the shell is asked by the desks thread (MoveJob).
//
// One window is taken, except in the grid layout, where a closed stack is taken as a whole: there a click opens it and each window
// can be had by itself. In the tilt layout a stack spreads out under the mouse, so there it is always the one card.
#pragma once

inline POINT Renderer::MouseAt() const { POINT p{}; GetCursorPos(&p); return {p.x - od.DesktopCoordinates.left, p.y - od.DesktopCoordinates.top}; }
inline bool Renderer::OnTop(const Card& c) const { return c.carry && (c.carry->at != Carry::Back || c.carry->k.x > .3f); }   // back in its stack it lies where it belongs, not over it
inline bool Renderer::Flying(const Card& c) const { return c.carry && c.carry->at == Carry::Land && open && !closing; }
// Where a card is drawn that is not in its place. rest, x, y: the plane it lies on and its centre there; pw, py: how wide its
// picture is, and how far below the centre of the card.
inline Renderer::Held Renderer::Hold(const Card& c, const Pose& rest, float x, float y, float pw, float py) const {
    const Carry& k = *c.carry; const float in = std::clamp(k.k.x, 0.f, 1.f), lift = std::clamp(k.lift.x, 0.f, 1.f) * in, fly = std::clamp(k.land.x, 0.f, 1.f);
    Pose ps = Lerp(rest, Pose{}, lift); Held o; o.pl = MakePlane(ps, (float)W, (float)H, D); float mx = 0, my = 0; if (!Unproject(o.pl, (float)k.m.x, (float)k.m.y, (float)W, (float)H, mx, my)) { mx = x - c.rx * k.s.x; my = y - c.ry * k.s.x; }
    o.x = x + (mx + c.rx * k.s.x - x) * in; o.y = y + (my + c.ry * k.s.x - y) * in; o.g = 1 + (k.s.x - 1) * in; o.a = 1 - std::clamp(k.out.x, 0.f, 1.f); o.fly = fly; o.lab = 1 - Smooth(0, .5f, lift);
    if (fly > 0) {   // onto the picture of the desktop, where the window is in it. One that is minimized is not in it, nor a pinned one of another monitor
        const RECT all{0, 0, W, H}; RECT part; const bool none = c.minimized || !IntersectRect(&part, &c.rect, &all); const float q = k.lq.x, w = none ? W * .5f : (float)(c.rect.right - c.rect.left), cx = none ? 0 : (c.rect.left + c.rect.right) * .5f - W * .5f, cy = none ? 0 : (c.rect.top + c.rect.bottom) * .5f - H * .5f, g = w * q / std::max(1.f, pw);
        o.pl = MakePlane(Lerp(ps, RowPose(), fly), (float)W, (float)H, D); o.x += (k.lx.x + cx * q - o.x) * fly; o.y += (cy * q - py * g - o.y) * fly; o.g += (g - o.g) * fly; if (none) o.a *= 1 - Smooth(.6f, 1, fly);
    }
    return o;
}
// Its size with the mouse there: small enough to see where it goes, and next to the row smaller than a desktop in it.
inline float Renderer::CarrySize(const Carry& k) const {
    const float away = std::min({.9f, 520 * S / k.w, 340 * S / k.h}), near_ = std::min({away, .8f * t.TileW(deskN, (float)W) * S / k.w, 1.6f * TileH() / k.h}), d = (t.rowY * H - TileH() - k.m.y) / (.4f * H); return near_ + (away - near_) * Smooth(0, 1, d);
}
// ---- taking it
inline void Renderer::PressAt(int x, int y) {
    press = {}; upDone = false; if (closing || layout || !t.live || !canEdit || !g_desks.movable) return; std::lock_guard<std::mutex> l(setM); int s, part = 0; std::shared_ptr<Card> c;
    if (HitCard((float)x, (float)y, s, c, part) && c->hwnd && (!part || (byKey && !Chosen(*c)))) press = {c->hwnd, c->pin, x, y};
}
inline void Renderer::DragMaybe(int x, int y) {   // the mouse is there now, with the button still down
    if (!press.h || drag || closing) return; const UINT dpi = GetDpiForWindow(g_hwnd); if (std::abs(x - press.x) <= GetSystemMetricsForDpi(SM_CXDRAG, dpi) && std::abs(y - press.y) <= GetSystemMetricsForDpi(SM_CYDRAG, dpi)) return;   // still a click
    const Press p = press; press = {}; std::lock_guard<std::mutex> l(setM); std::shared_ptr<Card> c; for (auto& k : sets[p.pin ? (int)kSetPin : curDesk]) if (k->hwnd == p.h && (p.pin || !k->pinned) && !k->carry) c = k; if (!c) { upDone = true; return; }   // it has gone meanwhile
    auto k = std::make_shared<Carry>(); k->k.x = k->k.target = 1; k->s.x = 1; k->lift.target = 1; k->m = {x, y}; k->f0 = sess.f.size(); k->t = NowMs(); const bool many = c->gn > 1 && !c->pin, whole = many && grid && !c->up; if (many && !whole) k->level = level;
    float gx = 0, gy = 0; const Plane pl = grid ? MakePlane(Pose{}, (float)W, (float)H, D) : MakePlane(c->pin ? PinPose() : ColPose(), (float)W, (float)H, D); Unproject(pl, (float)p.x, (float)p.y, (float)W, (float)H, gx, gy);
    k->w = grid ? c->gw.x : c->w; k->h = grid ? c->gw.x / Shape(*c) : c->h; auto take = [&](Card& o) {
        float x, y; if (grid) { const float own = o.gw.x * .5f / Shape(o), h = own + (std::min(own, o.ghm) - own) * (o.gs ? o.stk.x : 0); x = o.gx.x; y = o.gy.x + own - h - Scr(o); } else { x = o.ox.x; y = o.pos.x - scroll[o.pin ? (int)kSetPin : curDesk].x; }
        o.carry = k; o.rx = x - gx; o.ry = y - gy; };
    if (whole) { for (auto& o : sets[curDesk]) if (o->hwnd && !o->pinned && !o->loose && o->app == c->app) take(*o); } else { take(*c); c->loose = many; if (many) Stack(sets[curDesk], t.group); }
    level.clear(); fan.clear(); fanNext.clear(); fanAt = 0; navWin = nullptr; navAt = -1; navQ.clear(); byKey = false; hotCard = nullptr; hotBtn = 0; drag = k; carries.push_back(k); dirty = true;
}
// The desktop in the row it can be let go of on, deskN for the plus, or -1. Not the one it is on, and none for a window that is on all of them.
inline int Renderer::DropAt(const Carry& k) {
    const int i = HitTile((float)k.m.x, (float)k.m.y); if (i < 0 || Going(i)) return -1; std::lock_guard<std::mutex> l(setM);
    for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) if (c->carry.get() == &k && c->desk >= 0 && (i == deskN || i != (c->pin ? c->desk : curDesk))) return i; return -1;
}
// ---- letting go of it
inline void Renderer::PutBack(const std::shared_ptr<Carry>& k, bool reopen) {   // setM held
    k->at = Carry::Back; k->k.target = k->land.target = k->out.target = 0; k->t = NowMs(); bool any = false; for (auto& s : sets) for (auto& c : s) if (c->carry == k) { any |= c->loose; c->loose = false; }
    if (any) { Stack(sets[curDesk], t.group); if (reopen && grid && !k->level.empty()) OpenLevel(k->level); } if (drag == k) { drag = nullptr; over = -1; } dirty = true; WorkSoon();
}
inline void Renderer::DragEnd() { press = {}; if (!drag) return; upDone = true; std::lock_guard<std::mutex> l(setM); DragLog("put back"); PutBack(drag, !closing); }   // the button may still be down: letting go of it is no click
inline void Renderer::DragLog(const char* how) {
    std::vector<double> iv; int late = 0; for (size_t i = std::max<size_t>(1, drag->f0); i < sess.f.size(); ++i) if (sess.f[i].anim && !sess.f[i].gap && sess.f[i - 1].anim) { iv.push_back(sess.f[i].start - sess.f[i - 1].start); late += iv.back() > 1.5 * period; }
    std::sort(iv.begin(), iv.end()); if (iv.empty()) Log(L"drag: %hs", how); else Log(L"drag: %hs, %zu animated frames, interval median %.2f p99 %.2f max %.2f ms, %d late", how, iv.size(), iv[iv.size() / 2], iv[(size_t)(iv.size() * .99)], iv.back(), late);
}
inline bool Renderer::DropHere(int x, int y) {   // the button was let go of there. True: that was the end of a drag
    if (upDone) { upDone = false; return true; } DragMaybe(x, y); press = {}; if (!drag) { const bool gone = upDone; upDone = false; return gone; }
    drag->m = {x, y}; const int i = DropAt(*drag); if (i < 0) { DragEnd(); upDone = false; return true; }
    std::lock_guard<std::mutex> l(setM); DragLog(i == deskN ? "let go of on the plus" : "let go of on a desktop"); auto k = drag; auto j = std::make_shared<MoveJob>(); j->make = i == deskN; if (!j->make) j->to = desks[i].id;
    std::vector<std::pair<int, HWND>> w; for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) if (c->carry == k) w.push_back({c->z, c->hwnd}); std::sort(w.begin(), w.end()); for (auto& p : w) j->w.push_back(p.second);   // the one in front first
    k->job = j; k->at = Carry::Land; k->land.target = 1; k->t = NowMs(); AimCarry(*k); k->lx.Snap(); k->lq.Snap(); drag = nullptr; over = -1; dirty = true; return true;
}
inline void Renderer::AimCarry(Carry& k) const {   // where it lands. The row can change meanwhile, and a new desktop is there only after a moment
    int i = -1; if (k.job->state == 1 || !k.job->make) for (int d = 0; d < deskN && d < (int)desks.size(); ++d) if (desks[d].id == k.job->to) i = d;
    if (i >= 0) { k.lx.target = tileX[i].target; k.lq.target = t.TileW(deskN, (float)W) * S / W; } else if (k.job->make && k.job->state != 1) { k.lx.target = plusX.target; k.lq.target = 2 * PlusH() / W; }
}
inline void Renderer::SendMoves(bool all) { for (auto& k : carries) if (k->job && !k->sent && (all || !k->job->make || (live >= 0 && live == curDesk && deskS.x == (float)curDesk))) { k->sent = true; k->t = NowMs(); g_desks.Move(k->job); } }   // a new desktop, as with the plus, not while they slide

// Once a frame, before anything is drawn.
inline void Renderer::DragDue() {
    if (press.h) { const POINT m = MouseAt(); DragMaybe(m.x, m.y); } if (carries.empty()) return; if (drag) { drag->m = MouseAt(); over = DropAt(*drag); }
    SendMoves(false); const double now = NowMs(); std::lock_guard<std::mutex> l(setM);
    for (size_t n = carries.size(); n-- > 0;) {
        const auto k = carries[n]; bool here = false, away = false, any = false; for (int q = 0; q < kSets; ++q) for (auto& c : sets[q]) if (c->carry == k) { any = true; if (q == curDesk || q == kSetPin) here = true; else if (q < kMaxDesks) away = true; }
        if (k->at == Carry::With && !here) { upDone = true; DragLog(away ? "the desktop has changed" : "the window has gone"); if (away) PutBack(k, false); else k->at = Carry::Fade; if (drag == k) { drag = nullptr; over = -1; } }   // gone: it fades where it is
        if (!any) { carries.erase(carries.begin() + n); dirty = true; continue; }
        if (k->at == Carry::Land) Landing(k, now);
        else if (k->at == Carry::Back && k->k.x < .001f && k->land.x < .001f) { for (auto& s : sets) for (auto& c : s) if (c->carry == k) c->carry = nullptr; carries.erase(carries.begin() + n); dirty = true; }
    }
}
inline void Renderer::Landing(const std::shared_ptr<Carry>& k, double now) {   // setM held
    MoveJob& j = *k->job; AimCarry(*k); if (j.state == 2 || (k->sent && !j.state && now - k->t > 3000)) { if (!j.state) Log(L"drag: no answer from the shell"); PutBack(k, false); return; } if (j.state != 1) return;
    auto moved = [&](HWND h) { for (size_t i = 0; i < j.w.size(); ++i) if (j.w[i] == h) return (bool)j.ok[i]; return false; }; int to = -1; for (int d = 0; d < deskN && d < (int)desks.size(); ++d) if (desks[d].id == j.to) to = d;
    if (!k->told) {   // what was kept of a desktop when it was left is not what is on it now. Windows that were refused go back by themselves
        k->told = true; std::shared_ptr<Carry> back; for (int q : {curDesk, (int)kSetPin}) for (auto& c : sets[q]) { if (c->carry != k) continue; if (c->pin && c->desk >= 0 && c->desk < deskN && c->desk != live) { pic[c->desk].frozen = false; pic[c->desk].stale = true; } if (moved(c->hwnd)) continue; if (!back) { back = std::make_shared<Carry>(*k); back->job = nullptr; } c->carry = back; }
        if (back) { carries.push_back(back); PutBack(back, false); } }
    if (to >= 0 && to != live && pic[to].frozen) { pic[to].frozen = false; pic[to].stale = true; }
    if (k->land.x < .995f) return; if (!k->there) k->there = now;
    if (k->out.target < 1) {   // it stays until the picture of the desktop has the window
        bool in = to == live; if (to >= 0 && !in && pic[to].valid && !pic[to].stale) for (auto& c : sets[to]) in |= moved(c->hwnd) && (c->minimized || (c->cap && c->cap->srv)); if (in ? now - k->there > (to == live ? 120 : 0) : now - k->there > 900) { k->out.target = 1; dirty = true; } }
    if (k->out.x < .98f) return;
    for (int q = 0; q < kSets; ++q) for (auto& c : sets[q]) if (c->carry == k && (q != curDesk || now - k->there > 2500)) { c->carry = nullptr; c->loose = false; c->in.x = c->in.v = 0; }   // on this desktop until the worker has seen that it has gone; a pinned one comes back into its column
}
inline bool Renderer::DragMoving() const {   // is there anything new to draw
    for (auto& k : carries) { if (k->at != Carry::With || !k->k.Rest() || !k->lift.Rest(1e-3f, 1e-2f) || k->s.x != k->s.target) return true; const POINT m = MouseAt(); if (m.x != dragAt.x || m.y != dragAt.y) return true; } return false;
}
inline bool Renderer::StepDrag(float dt) {   // true while anything moves
    bool mv = false; auto ease = [&](Spring& s, float ms, float e = 5e-4f) { s.Step(dt, Spring::Omega(ms)); if (s.Rest(e, e * 10)) s.Snap(); else mv = true; };
    for (auto& k : carries) { if (k->at == Carry::With) k->s.target = CarrySize(*k); ease(k->k, 280); ease(k->lift, 200); ease(k->s, 170); ease(k->land, 260); ease(k->lx, 240, .05f); ease(k->lq, 240, 1e-5f); ease(k->out, 110); mv |= k->at != Carry::With; }
    for (int i = 0; i <= kMaxDesks; ++i) { tileDrop[i].target = drag && (i == kMaxDesks ? over >= 0 && over == deskN : i == over && over < deskN) ? 1.f : 0.f; ease(tileDrop[i], 110); } return mv;
}
inline void Renderer::DragHover() {   // instead of Hover, while a card is with the mouse
    std::lock_guard<std::mutex> l(setM); hotCard = nullptr; hotBtn = 0; hotTile = -1; for (auto& q : sets) for (auto& c : q) c->hover.target = 0; for (int i = 0; i < kMaxDesks; ++i) tileHover[i].target = i == over && over < deskN ? 1.f : 0.f; plusHover.target = over >= 0 && over == deskN ? 1.f : 0.f; g_hand = true;
}
