#pragma once

#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "gdiplus.lib")

namespace traymenu {

static constexpr UINT kPickMessage = WM_APP + 51;

struct Item {
    int id = 0;
    std::wstring text;
    std::wstring shortcut;
    bool separator = false;
};

struct Row {
    Item item;
    RECT rect{};
    float shortcutW = 0.0f;
};

static HWND g_hwnd = nullptr;
static HWND g_owner = nullptr;
static HWND g_prevFg = nullptr;
static std::vector<Item> g_items;
static std::vector<Row> g_rows;
static int g_hot = -1;
static int g_pressed = -1;
static bool g_open = false;
static bool g_closing = false;
static bool g_gdiStarted = false;
static ULONG_PTR g_gdiToken = 0;
static float g_scale = 1.0f;
static int g_shadow = 13;
static int g_drop = 4;
static int g_wx = 0, g_wy = 0, g_ww = 0, g_wh = 0;
static int g_panelW = 0, g_panelH = 0;
static RECT g_panel{};

static void RoundPath(Gdiplus::GraphicsPath &path, const Gdiplus::RectF &rect, float radius) {
    const float r = (std::min)(radius, (std::min)(rect.Width, rect.Height) * 0.5f);
    if (r <= 0.5f) {
        path.AddRectangle(rect);
        return;
    }
    const float d = r * 2.0f;
    path.AddArc(rect.X, rect.Y, d, d, 180.0f, 90.0f);
    path.AddArc(rect.GetRight() - d, rect.Y, d, d, 270.0f, 90.0f);
    path.AddArc(rect.GetRight() - d, rect.GetBottom() - d, d, d, 0.0f, 90.0f);
    path.AddArc(rect.X, rect.GetBottom() - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

static float TextWidth(Gdiplus::Graphics &g, const std::wstring &text, const Gdiplus::Font &font) {
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font, Gdiplus::PointF(0.0f, 0.0f),
                    Gdiplus::StringFormat::GenericTypographic(), &bounds);
    return bounds.Width;
}

static void DrawText(Gdiplus::Graphics &g, const std::wstring &text, const Gdiplus::Font &font,
                     const Gdiplus::Color &color, const Gdiplus::RectF &rect, Gdiplus::StringAlignment alignment) {
    Gdiplus::StringFormat format;
    format.SetAlignment(alignment);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush brush(color);
    g.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, rect, &format, &brush);
}

static bool BuildLayout() {
    if (g_items.empty()) return false;
    const float s = g_scale;
    const int pad = static_cast<int>(std::lround(7.0f * s));
    const int rowH = static_cast<int>(std::lround(40.0f * s));
    const int sepH = static_cast<int>(std::lround(9.0f * s));
    const float sidePad = 14.0f * s;
    const float shortcutGap = 24.0f * s;
    const bool zh = g_zh;
    const wchar_t *family = zh ? L"Microsoft YaHei UI" : L"Segoe UI";

    float maxContent = 0.0f;
    Gdiplus::Bitmap probe(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics measure(&probe);
    measure.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    Gdiplus::Font itemFont(family, 14.5f * s, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(family, 11.5f * s, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    for (const Item &item : g_items) {
        if (item.separator) continue;
        float w = TextWidth(measure, item.text, itemFont);
        if (!item.shortcut.empty()) w += shortcutGap + TextWidth(measure, item.shortcut, smallFont);
        maxContent = (std::max)(maxContent, w);
    }

    g_panelW = static_cast<int>(std::ceil((std::max)(190.0f * s, maxContent + sidePad * 2.0f + pad * 2.0f)));
    g_panelW = (std::min)(g_panelW, static_cast<int>(std::lround(360.0f * s)));
    g_shadow = static_cast<int>(std::lround(13.0f * s));
    g_drop = static_cast<int>(std::lround(4.0f * s));

    g_rows.clear();
    int y = g_shadow + pad;
    const int x = g_shadow + pad;
    const int w = g_panelW - pad * 2;
    for (const Item &item : g_items) {
        Row row;
        row.item = item;
        const int h = item.separator ? sepH : rowH;
        row.rect = {x, y, x + w, y + h};
        if (!item.separator && !item.shortcut.empty()) row.shortcutW = TextWidth(measure, item.shortcut, smallFont);
        g_rows.push_back(std::move(row));
        y += h;
    }
    g_panelH = y + pad - g_shadow;
    g_ww = g_panelW + g_shadow * 2;
    g_wh = g_panelH + g_shadow * 2 + g_drop;
    g_panel = {g_shadow, g_shadow, g_shadow + g_panelW, g_shadow + g_panelH};
    return true;
}

static void Paint() {
    if (!g_hwnd || g_ww <= 0 || g_wh <= 0) return;
    const float s = g_scale;
    const bool zh = g_zh;
    const wchar_t *family = zh ? L"Microsoft YaHei UI" : L"Segoe UI";

    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = g_ww;
    info.bmiHeader.biHeight = -g_wh;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP dib = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, dib);

    {
        Gdiplus::Bitmap bitmap(g_ww, g_wh, g_ww * 4, PixelFormat32bppPARGB, static_cast<BYTE *>(bits));
        Gdiplus::Graphics g(&bitmap);
        g.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        const Gdiplus::RectF panel(static_cast<float>(g_panel.left), static_cast<float>(g_panel.top),
                                   static_cast<float>(g_panelW), static_cast<float>(g_panelH));
        const float radius = 12.0f * s;
        for (int depth = g_shadow; depth >= 1; --depth) {
            Gdiplus::RectF shadow(panel.X - depth, panel.Y - depth + g_drop,
                                  panel.Width + depth * 2.0f, panel.Height + depth * 2.0f);
            Gdiplus::GraphicsPath path;
            RoundPath(path, shadow, radius + depth * 0.55f);
            Gdiplus::SolidBrush soft(Gdiplus::Color(6, 0, 0, 0));
            g.FillPath(&soft, &path);
        }

        Gdiplus::GraphicsPath panelPath;
        RoundPath(panelPath, panel, radius);
        Gdiplus::LinearGradientBrush fill(panel, Gdiplus::Color(255, 28, 35, 48),
                                          Gdiplus::Color(255, 20, 25, 34),
                                          Gdiplus::LinearGradientModeVertical);
        g.FillPath(&fill, &panelPath);
        Gdiplus::Pen border(Gdiplus::Color(245, 58, 70, 91), (std::max)(1.0f, 1.0f * s));
        g.DrawPath(&border, &panelPath);

        Gdiplus::Font itemFont(family, 14.5f * s, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(family, 11.5f * s, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        for (size_t i = 0; i < g_rows.size(); ++i) {
            const Row &row = g_rows[i];
            const Gdiplus::RectF rect(static_cast<float>(row.rect.left), static_cast<float>(row.rect.top),
                                      static_cast<float>(row.rect.right - row.rect.left),
                                      static_cast<float>(row.rect.bottom - row.rect.top));
            if (row.item.separator) {
                const float y = rect.Y + rect.Height * 0.5f;
                Gdiplus::Pen line(Gdiplus::Color(255, 51, 61, 79), (std::max)(1.0f, 1.0f * s));
                g.DrawLine(&line, rect.X + 7.0f * s, y, rect.GetRight() - 7.0f * s, y);
                continue;
            }
            const bool hot = static_cast<int>(i) == g_hot;
            if (hot) {
                Gdiplus::RectF pill(rect.X + 3.0f * s, rect.Y + 2.0f * s,
                                    rect.Width - 6.0f * s, rect.Height - 4.0f * s);
                Gdiplus::GraphicsPath pillPath;
                RoundPath(pillPath, pill, 7.0f * s);
                Gdiplus::LinearGradientBrush pillFill(pill, Gdiplus::Color(255, 49, 72, 116),
                                                      Gdiplus::Color(255, 39, 57, 94),
                                                      Gdiplus::LinearGradientModeVertical);
                g.FillPath(&pillFill, &pillPath);
            }
            const float left = rect.X + 14.0f * s;
            float right = rect.GetRight() - 14.0f * s;
            if (!row.item.shortcut.empty()) {
                const float shortcutLeft = right - row.shortcutW - 2.0f * s;
                Gdiplus::RectF shortcutRect(shortcutLeft, rect.Y, row.shortcutW + 2.0f * s, rect.Height);
                DrawText(g, row.item.shortcut, smallFont, Gdiplus::Color(255, 145, 157, 180),
                         shortcutRect, Gdiplus::StringAlignmentFar);
                right = shortcutLeft - 22.0f * s;
            }
            Gdiplus::RectF textRect(left, rect.Y, (std::max)(1.0f, right - left), rect.Height);
            const Gdiplus::Color ink = hot ? Gdiplus::Color(255, 248, 250, 255)
                                           : Gdiplus::Color(255, 229, 235, 247);
            DrawText(g, row.item.text, itemFont, ink, textRect, Gdiplus::StringAlignmentNear);
        }
        g.Flush(Gdiplus::FlushIntentionSync);
    }

    POINT dst{g_wx, g_wy};
    POINT src{0, 0};
    SIZE size{g_ww, g_wh};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_hwnd, screen, &dst, &size, mem, &src, 0, &blend, ULW_ALPHA);

    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

static int HitTest(POINT pt) {
    if (pt.x < g_panel.left || pt.x >= g_panel.right || pt.y < g_panel.top || pt.y >= g_panel.bottom) return -1;
    for (size_t i = 0; i < g_rows.size(); ++i) {
        const Row &row = g_rows[i];
        if (!row.item.separator && pt.x >= row.rect.left && pt.x < row.rect.right &&
            pt.y >= row.rect.top && pt.y < row.rect.bottom) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

static void Close(bool restoreFocus) {
    if (!g_open && !g_hwnd) return;
    if (g_closing) return;
    g_closing = true;
    if (g_hwnd) {
        if (GetCapture() == g_hwnd) ReleaseCapture();
        ShowWindow(g_hwnd, SW_HIDE);
    }
    g_open = false;
    g_hot = g_pressed = -1;
    g_closing = false;
    if (restoreFocus && g_prevFg && g_prevFg != g_owner && IsWindow(g_prevFg)) SetForegroundWindow(g_prevFg);
    g_prevFg = nullptr;
}

static void Pick(int row) {
    if (row < 0 || row >= static_cast<int>(g_rows.size()) || g_rows[row].item.separator) return;
    const int id = g_rows[row].item.id;
    const HWND owner = g_owner;
    Close(false);
    PostMessageW(owner, kPickMessage, static_cast<WPARAM>(id), 0);
}

static void MoveHighlight(int step) {
    if (g_rows.empty()) return;
    int at = g_hot;
    for (size_t n = 0; n < g_rows.size(); ++n) {
        at = ((at + step) % static_cast<int>(g_rows.size()) + static_cast<int>(g_rows.size())) %
             static_cast<int>(g_rows.size());
        if (!g_rows[at].item.separator) {
            g_hot = at;
            Paint();
            return;
        }
    }
}

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_NCCALCSIZE: return 0;
    case WM_NCHITTEST: {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &pt);
        return pt.x >= g_panel.left && pt.x < g_panel.right && pt.y >= g_panel.top && pt.y < g_panel.bottom
                   ? HTCLIENT
                   : HTTRANSPARENT;
    }
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        const int hot = HitTest(pt);
        if (hot != g_hot) {
            g_hot = hot;
            Paint();
        }
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, h, 0};
        TrackMouseEvent(&track);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_hot != -1) {
            g_hot = -1;
            Paint();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        g_pressed = HitTest(pt);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT pt{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        const int hot = HitTest(pt);
        if (hot >= 0 && hot == g_pressed) Pick(hot);
        else if (hot < 0) Close(true);
        g_pressed = -1;
        return 0;
    }
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        g_pressed = -2;
        return 0;
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
        Close(true);
        return 0;
    case WM_CAPTURECHANGED:
        if (g_open && !g_closing) Close(true);
        return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) Close(true);
        else if (w == VK_UP) MoveHighlight(-1);
        else if (w == VK_DOWN || w == VK_TAB) MoveHighlight((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        else if (w == VK_HOME) {
            g_hot = -1;
            MoveHighlight(1);
        } else if (w == VK_END) {
            g_hot = static_cast<int>(g_rows.size());
            MoveHighlight(-1);
        } else if (w == VK_RETURN && g_hot >= 0) Pick(g_hot);
        else return 0;
        return 0;
    case WM_DESTROY:
        g_hwnd = nullptr;
        g_open = false;
        return 0;
    default:
        return DefWindowProcW(h, m, w, l);
    }
}

static bool KeyMessage(UINT m, WPARAM w) {
    if (!g_open || (m != WM_KEYDOWN && m != WM_SYSKEYDOWN)) return false;
    switch (w) {
    case VK_ESCAPE:
        Close(true);
        return true;
    case VK_UP:
        MoveHighlight(-1);
        return true;
    case VK_DOWN:
        MoveHighlight(1);
        return true;
    case VK_TAB:
        MoveHighlight((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
        return true;
    case VK_HOME:
        g_hot = -1;
        MoveHighlight(1);
        return true;
    case VK_END:
        g_hot = static_cast<int>(g_rows.size());
        MoveHighlight(-1);
        return true;
    case VK_RETURN:
        if (g_hot >= 0) Pick(g_hot);
        return true;
    default:
        return false;
    }
}

static bool IsOpen() { return g_open; }

static void Open(HWND owner, const std::vector<Item> &items, POINT at) {
    Close(false);
    if (items.empty()) return;

    if (!g_gdiStarted) {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&g_gdiToken, &input, nullptr) != Gdiplus::Ok) return;
        g_gdiStarted = true;
    }

    g_owner = owner;
    g_prevFg = GetForegroundWindow();
    g_items = items;
    g_hot = g_pressed = -1;

    const HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
    UINT dpi = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpi))) dpi = GetDpiForWindow(owner);
    if (!dpi) dpi = 96;
    g_scale = static_cast<float>(dpi) / 96.0f;
    if (!BuildLayout()) return;

    if (!g_hwnd) {
        static const bool registered = [] {
            WNDCLASSEXW wc{sizeof(wc)};
            wc.lpfnWndProc = Proc;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.lpszClassName = L"DesktopTilt.traymenu";
            return RegisterClassExW(&wc) != 0;
        }();
        if (!registered) return;
        g_hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE,
                                 L"DesktopTilt.traymenu", L"", WS_POPUP, 0, 0, g_ww, g_wh, owner, nullptr,
                                 GetModuleHandleW(nullptr), nullptr);
        if (!g_hwnd) return;
    }

    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(monitor, &mi)) return;
    const int gap = static_cast<int>(std::lround(8.0f * g_scale));
    int px = at.x;
    int py = at.y;
    if (px + g_panelW + gap > mi.rcWork.right) px = at.x - g_panelW;
    if (py + g_panelH + gap > mi.rcWork.bottom) py = at.y - g_panelH;
    px = (std::max)(static_cast<int>(mi.rcWork.left) + gap,
                    (std::min)(px, static_cast<int>(mi.rcWork.right) - g_panelW - gap));
    py = (std::max)(static_cast<int>(mi.rcWork.top) + gap,
                    (std::min)(py, static_cast<int>(mi.rcWork.bottom) - g_panelH - gap));
    g_wx = px - g_shadow;
    g_wy = py - g_shadow;
    g_ww = g_panelW + g_shadow * 2;
    g_wh = g_panelH + g_shadow * 2 + g_drop;
    g_panel = {g_shadow, g_shadow, g_shadow + g_panelW, g_shadow + g_panelH};

    SetForegroundWindow(owner);
    Paint();
    g_open = true;
    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    SetWindowPos(g_hwnd, HWND_TOPMOST, g_wx, g_wy, g_ww, g_wh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetCapture(g_hwnd);
    SetFocus(g_hwnd);
}

}  // namespace traymenu
