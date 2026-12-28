// The menu of a window: Shift and the right mouse button on a card. The view draws it itself, as its buttons: a menu of Windows, or any
// other window, would be in the captured desktop and so in the view a second time, and it would need the keyboard focus. The state is
// the render thread's; the worker writes the texts and finds out what can be done (FillMenu), the shell of the program takes the keys.
//
// It lies beside the pointer and never under it, so that neither the click that opens it nor a second one right after can land on one of its rows.
#pragma once
#include "endtask.h"

struct Menu {
    enum Act { Minimize, Close, CloseAll, End }; struct Row { Act act; bool on; float y, h; };   // y: from the top of the menu, px
    // What it was opened for. stack: a closed stack, so only what is for all of it. many: how many windows lie in the stack it is of. at: the mouse, px of the monitor.
    HWND h = nullptr; bool pin = false, stack = false; int desk = 0, many = 1; std::wstring app, title; POINT at{}; UINT dpi = 96; int W = 0, H = 0; POINT corner{};
    // Filled by the worker, and not touched any more once it is ready. line: where the line above the last row is.
    std::atomic<bool> ready{false}; Tex text; float x = 0, y = 0, w = 0, hh = 0, line = 0; std::vector<Row> rows; EndTask task;
    int hot = -1, down = -1; bool shown = false, over = false; POINT mouse{-1, -1}; Spring in;   // the row that stands out; the one the button went down on. over: the mouse is on the menu
    float K() const { return dpi / 96.f; }
    bool Over(float px, float py) const { return ready && px >= x && px < x + w && py >= y && py < y + hh; }
    int At(float px, float py) const { if (Over(px, py)) for (size_t i = 0; i < rows.size(); ++i) if (py >= y + rows[i].y && py < y + rows[i].y + rows[i].h) return (int)i; return -1; }
};

// ---- the worker's part. As large as Windows draws its menus on that monitor, and in its words.
static void FillMenu(Painter& p, Menu& m) {
    const float k = m.K(), size = 14; auto px = [&](float v) { return std::round(v * k); };
    auto width = [&](const std::wstring& s, float size) { ComPtr<IDWriteTextFormat> f; ComPtr<IDWriteTextLayout> l; DWRITE_TEXT_METRICS t{}; p.dw->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-cn", &f); if (f && SUCCEEDED(p.dw->CreateTextLayout(s.c_str(), (UINT)s.size(), f.Get(), 4096, 64, &l))) l->GetMetrics(&t); return t.widthIncludingTrailingWhitespace; };
    struct Line { Menu::Act act; std::wstring text; bool on; }; std::vector<Line> v; const std::wstring all = TR(L"关闭所有窗口 (", L"Close all windows (") + std::to_wstring(m.many) + L")";
    if (!m.stack) { v.push_back({Menu::Minimize, TR(L"最小化", L"Minimize"), !IsIconic(m.h) && IsWindowEnabled(m.h) && (GetWindowLongW(m.h, GWL_STYLE) & WS_MINIMIZEBOX)}); v.push_back({Menu::Close, TR(L"关闭窗口", L"Close window"), true}); }
    if (m.many > 1) v.push_back({Menu::CloseAll, all, true}); if (!m.stack) v.push_back({Menu::End, TR(L"结束任务", L"End task"), m.task.Find(m.h)});
    float w = m.stack ? 0 : std::min(width(m.title, 12.5f), 260.f); for (auto& l : v) w = std::max(w, width(l.text, size)); m.w = px(std::clamp(std::ceil(w) + 1 + 34, 168.f, 340.f)); float y = px(5); if (!m.stack) y += px(28);   // one more: the widest row has to fit after the rounding, or it ends in dots
    for (auto& l : v) { if (l.act == Menu::End) { m.line = y + px(4); y += px(9); } m.rows.push_back({l.act, l.on, y, px(32)}); y += px(32); } m.hh = y + px(5);
    Painter::Canvas c; if (p.Begin(c, (m.w - .01f) / k, (m.hh - .01f) / k, k)) {   // white, and used as a mask
        const float in = 17, tw = m.w / k - 2 * in; if (!m.stack) c.Text(m.title, in, 6, tw, 28, 12.5f, 0xffffff, .62f); for (size_t i = 0; i < v.size(); ++i) c.Text(v[i].text, in, m.rows[i].y / k, tw, m.rows[i].h / k, size, 0xffffff, v[i].on ? .96f : .36f); m.text = p.End(c); }
    const float gap = px(8), edge = px(8); m.x = m.at.x + gap; if (m.x + m.w > m.W - edge) m.x = m.at.x - gap - m.w; m.y = std::clamp((float)m.at.y - px(6), edge, std::max(edge, m.H - edge - m.hh));
    std::wstring s; for (auto& r : m.rows) { wchar_t b[64]; swprintf_s(b, L"%ls %ls%ld,%ld", s.empty() ? L"" : L";", r.act == Menu::Minimize ? L"minimize " : r.act == Menu::Close ? L"close " : r.act == Menu::CloseAll ? L"all " : L"end ", m.corner.x + (long)(m.x + m.w / 2), m.corner.y + (long)(m.y + r.y + r.h / 2)); s += b; if (!r.on) s += L" off"; }
    Log(L"menu: %.0fx%.0f at %ld,%ld;%ls", m.w, m.hh, m.corner.x + (long)m.x, m.corner.y + (long)m.y, s.c_str());
}

// ---- the render thread's
inline void Renderer::MenuOpen(POINT from, POINT to) {   // where the button went down, and where it was let go of: the same card, or nothing
    if (menu && menu->Over((float)to.x, (float)to.y)) return; MenuClose(); if (closing || layout || drag) return; std::lock_guard<std::mutex> l(setM); int s, part; std::shared_ptr<Card> a, c;
    if (!HitCard((float)from.x, (float)from.y, s, a, part) || !HitCard((float)to.x, (float)to.y, s, c, part) || a != c || !c->hwnd) return;
    auto m = std::make_shared<Menu>(); m->h = c->hwnd; m->pin = c->pin; m->desk = curDesk; m->app = c->app; m->title = c->title; m->at = to; m->dpi = ptrDpi ? ptrDpi : 96; m->W = W; m->H = H; m->corner = {mon.left, mon.top};
    m->many = c->gn > 1 && !c->pin ? c->gn : 1; m->stack = m->many > 1 && !c->up && (grid || c->stk.target > .5f);   // closed: which of its windows would the rest be for
    navWin = nullptr; navAt = -1; navQ.clear(); byKey = holdNav = findNew = false; menu = m; dirty = true; WorkSoon();
}
inline void Renderer::MenuClose() { if (!menu) return; { std::lock_guard<std::mutex> l(setM); menu = nullptr; } PostMessageW(g_hwnd, WM_APP_MENU, 0, 0); dirty = true; }
// Once a frame. The menu goes with its window, and when the stack it counts has become another.
inline void Renderer::MenuDue() {
    if (!menu) return; bool there = false; if (!closing && curDesk == menu->desk && IsWindow(menu->h)) { std::lock_guard<std::mutex> l(setM); for (auto& c : sets[menu->pin ? (int)kSetPin : curDesk]) there |= c->hwnd == menu->h && c->hit && !c->pinned && !c->carry && (menu->pin || std::max(1, c->gn) == menu->many); }
    if (!there) { MenuClose(); return; } if (menu->ready && !menu->shown) { menu->shown = true; menu->in.target = 1; dirty = true; PostMessageW(g_hwnd, WM_APP_MENU, 1, 0); }
}
inline void Renderer::MenuStep(int by) {   // to the next row that can be chosen, and round
    if (!menu->shown) return; const int n = (int)menu->rows.size(); int i = menu->hot < 0 && by < 0 ? 0 : menu->hot; for (int k = 0; k < n; ++k) { i = (i + by + n) % n; if (menu->rows[i].on) { menu->hot = i; dirty = true; return; } }
}
inline void Renderer::MenuDo(int row) {
    if (row < 0 || !menu || !menu->shown || !menu->rows[row].on) return; const auto m = menu; const auto act = m->rows[row].act; MenuClose(); menuGone = NowMs();
    std::vector<std::shared_ptr<Card>> v; { std::lock_guard<std::mutex> l(setM); for (auto& c : sets[m->pin ? (int)kSetPin : curDesk]) if (act == Menu::CloseAll ? c->hwnd && !c->pinned && c->app == m->app : c->hwnd == m->h) v.push_back(c); } if (v.empty()) return;
    if (act == Menu::Close) CloseCard(*v[0]); else if (act == Menu::CloseAll) for (auto& c : v) CloseCard(*c, false);
    else if (act == Menu::Minimize) { if (!PostMessageW(m->h, WM_SYSCOMMAND, SC_MINIMIZE, 0)) Log(L"cannot ask the window to minimize (%lu)", GetLastError()); WorkSoon(1500); }
    else { const bool ok = m->task.End(); Log(L"end task: %ls (%lu) %ls %lu", m->task.exe.c_str(), m->task.pid, ok ? L"done" : L"REFUSED", ok ? 0 : GetLastError()); if (!ok) { std::lock_guard<std::mutex> l(setM); v[0]->stuck = true; } WorkSoon(3000); }
}
inline bool Renderer::MenuCommand(const Cmd& c) {   // true: that was for the menu
    if (c.id == CMD_MENU) { MenuOpen({GET_X_LPARAM(c.a), GET_Y_LPARAM(c.a)}, {GET_X_LPARAM(c.b), GET_Y_LPARAM(c.b)}); return true; }
    if (menuEat && (c.id == CMD_CLICK || c.id == CMD_DRAGEND)) { menuEat = c.id == CMD_CLICK; return true; }   // the button went down beside the menu, which closed it: letting go of it is no click
    if (!menu) { if (c.id == CMD_DOWN && NowMs() - menuGone < 300) { menuEat = true; return true; } return c.id == CMD_MENUKEY; }   // the second click of a double click
    switch (c.id) {
    case CMD_MENUKEY: if (c.a) MenuStep(c.a); else MenuDo(menu->hot); return true;
    case CMD_NAV: if (c.b) break; MenuStep(c.a); return true;   // the keys for up and down, and Space, as they are set
    case CMD_PICK: if (c.b && !c.a) MenuDo(menu->hot); return true;
    case CMD_SIDE: case CMD_WHEEL: case CMD_DRAGEND: case CMD_FIND: return true;   // nothing is typed into the search meanwhile
    case CMD_DOWN: if (menu->shown && menu->Over((float)c.a, (float)c.b)) menu->down = menu->At((float)c.a, (float)c.b); else { MenuClose(); menuEat = true; menuGone = NowMs(); } return true;
    case CMD_CLICK: { const int i = menu->At((float)c.a, (float)c.b), was = menu->down; menu->down = -1; if (i >= 0 && i == was) MenuDo(i); return true; }
    case CMD_BACK: return false;   // one step back is the menu: Handle
    }
    MenuClose(); return false;
}
inline void Renderer::MenuHover() {   // instead of Hover, while there is a menu: its window stays the one that stands out, and a stack stays as it is
    const POINT p{g_mx, g_my}; if (menu->shown && (p.x != menu->mouse.x || p.y != menu->mouse.y)) {   // moving beside the menu leaves the row that the keys have chosen
        menu->mouse = p; const bool was = menu->over; menu->over = menu->Over((float)p.x, (float)p.y); int i = menu->At((float)p.x, (float)p.y); if (i >= 0 && !menu->rows[i].on) i = -1; if ((menu->over || was) && i != menu->hot) { menu->hot = i; dirty = true; } }
    std::lock_guard<std::mutex> l(setM); hotBtn = 0; hotTile = -1; hotCard = nullptr; g_hand = false; for (int i = 0; i < kMaxDesks; ++i) tileHover[i].target = 0; plusHover.target = 0;
    for (auto& q : sets) for (auto& c : q) { const float to = c->hwnd == menu->h && c->pin == menu->pin ? 1.f : 0.f; if (c->hover.target != to) { c->hover.target = to; dirty = true; } }
}
inline bool Renderer::StepMenu(float dt) { if (!menu || !menu->shown) return false; menu->in.Step(dt, Spring::Omega(90)); if (!menu->in.Rest()) return true; menu->in.Snap(); return false; }
inline void Renderer::MenuDraw() {
    if (!menu || !menu->shown) return; const Menu& m = *menu; const float k = m.K(), a = std::clamp(m.in.x, 0.f, 1.f), x = m.x - W * .5f, y = m.y - H * .5f, hw = m.w * .5f, hh = m.hh * .5f, r = 8 * k; const Plane p = MakePlane(Pose{}, (float)W, (float)H, D);
    auto fill = [&](float cx, float cy, float w, float h, float rr, float cr, float cg, float cb, float o) { CB q = Base(p, cx, cy, w, h, rr, 2, 5); q.col[0] = cr; q.col[1] = cg; q.col[2] = cb; q.col[3] = o * a; Quad(q, nullptr); };
    Shadow(p, x + hw, y + hh, hw, hh, r, 28 * k, 8 * k, .5f * a); fill(x + hw, y + hh, hw, hh, r, .0185f, .0200f, .0250f, 1); Ring(p, x + hw, y + hh, hw, hh, r, std::max(1.f, std::round(k)), .16f * a, 1, 1, 1);
    if (const float l = std::max(1.f, std::round(k)); m.line > 0) fill(x + hw, y + m.line + l * .5f, hw - 10 * k, l * .5f, 0, 1, 1, 1, .12f);
    if (m.hot >= 0) { const Menu::Row& o = m.rows[m.hot]; const float cy = y + o.y + o.h * .5f; if (o.act == Menu::End) fill(x + hw, cy, hw - 5 * k, o.h * .5f - k, 5 * k, .55f, .03f, .02f, 1); else fill(x + hw, cy, hw - 5 * k, o.h * .5f - k, 5 * k, 1, 1, 1, .09f); }
    if (auto* s = m.text.srv.Get()) { CB q = Base(p, x + m.text.w * .5f, y + m.text.h * .5f, m.text.w * .5f, m.text.h * .5f, 0, 0, 4); q.col[3] = a; Quad(q, s); }
}
