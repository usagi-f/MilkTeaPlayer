// Colours and small drawing helpers shared by all windows.
#pragma once

#include <windows.h>

#include <algorithm>
#include <string>

#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <gdiplus.h>

#include "strings.h"

namespace theme {
struct Colors {
    bool dark;  // whether title bars and menus are dark as well
    COLORREF background, bar, hover, track, text, dim, accent;
    COLORREF boost;  // volume above 100%, errors
};

constexpr COLORREF mix(COLORREF a, COLORREF b, int percentOfB) {
    auto channel = [=](int shift) {
        int x = (a >> shift) & 255, y = (b >> shift) & 255;
        return COLORREF(x + (y - x) * percentOfB / 100) << shift;
    };
    return channel(0) | channel(8) | channel(16);
}

// 0xRRGGBB, as colours are usually written.
constexpr COLORREF hex(unsigned v) { return RGB(v >> 16, v >> 8, v); }

// Derives the shades in between from the background and the text colour.
constexpr Colors preset(bool dark, unsigned background, unsigned text, unsigned accent,
                        unsigned boost) {
    COLORREF b = hex(background), t = hex(text);
    return {dark,          b, mix(b, t, 6), mix(b, t, dark ? 17 : 14), mix(b, t, dark ? 29 : 25), t,
            mix(b, t, dark ? 64 : 74), hex(accent), hex(boost)};
}

// The settings store the position in this list, so new themes go at the end.
constexpr Colors kPresets[] = {
    {true, RGB(24, 22, 21), RGB(34, 31, 29), RGB(58, 52, 48), RGB(82, 74, 69),
     RGB(236, 228, 220), RGB(160, 150, 142), RGB(214, 172, 130), RGB(226, 122, 84)},
    {true, RGB(0, 0, 0), RGB(12, 12, 12), RGB(44, 44, 44), RGB(70, 70, 70),
     RGB(240, 240, 240), RGB(150, 150, 150), RGB(210, 210, 210), RGB(240, 120, 90)},
    {true, RGB(17, 21, 32), RGB(25, 31, 46), RGB(45, 55, 80), RGB(66, 78, 106),
     RGB(224, 231, 244), RGB(140, 152, 178), RGB(112, 168, 246), RGB(244, 138, 104)},
    {true, RGB(19, 24, 19), RGB(27, 34, 27), RGB(48, 60, 46), RGB(70, 84, 67),
     RGB(228, 235, 222), RGB(146, 160, 140), RGB(156, 194, 110), RGB(232, 146, 84)},
    {false, RGB(250, 246, 240), RGB(240, 232, 222), RGB(224, 211, 196),
     RGB(202, 187, 170), RGB(58, 44, 36), RGB(122, 104, 92), RGB(168, 110, 62),
     RGB(200, 72, 40)},
    preset(true, 0x2B1D16, 0xF3E6D8, 0xE8B98A, 0xF08058),   // strong tea
    preset(true, 0x231418, 0xF6E4E6, 0xF08CA0, 0xFFA260),   // berry
    preset(true, 0x201016, 0xF4E1E4, 0xE0566E, 0xFFA050),   // wine
    preset(true, 0x1C1626, 0xEAE4F6, 0xB594F0, 0xFF8E70),   // lavender
    preset(true, 0x14122A, 0xE6E4FA, 0x8C8CFF, 0xFF8F78),   // indigo
    preset(true, 0x0E1C24, 0xDCEEF4, 0x4CC2E0, 0xFF9468),   // sea
    preset(true, 0x0F1F1D, 0xDDF2EC, 0x4FD1B0, 0xFF9A66),   // mint
    preset(true, 0x1E1E12, 0xF2F0DC, 0xE6CE5A, 0xFF8A5A),   // lemon
    preset(true, 0x22180E, 0xF6E9D8, 0xF5A742, 0xFF7058),   // amber
    preset(true, 0x1B1D20, 0xE6E9ED, 0x9DB4CC, 0xF28C6A),   // slate
    preset(true, 0x2E3440, 0xECEFF4, 0x88C0D0, 0xE8927A),   // frost
    preset(true, 0x1A1A1E, 0xF0F0F4, 0xFF6EB4, 0xFFB050),   // neon pink
    preset(false, 0xFFFFFF, 0x222222, 0x2B6CD4, 0xD0451F),  // white
    preset(false, 0xF3F4F6, 0x23272E, 0x4B5A70, 0xCC4A22),  // light grey
    preset(false, 0xFFF3F5, 0x452730, 0xB4385A, 0xB85A00),  // cherry
    preset(false, 0xF6F2FD, 0x322648, 0x7A50C8, 0xC8452A),  // lilac
    preset(false, 0xEEF6FC, 0x1C3242, 0x17699A, 0xC84A22),  // sky
    preset(false, 0xF1F7EC, 0x26351E, 0x3E7428, 0xC25218),  // young leaves
    preset(false, 0xFFF8E4, 0x43341A, 0x8E5E00, 0xC8431E),  // custard
};
constexpr int kPresetCount = int(sizeof kPresets / sizeof *kPresets);

inline Colors colors = kPresets[0];

// Selects a preset, also for the menus Windows draws. Windows have to be repainted.
void select(int preset);
// Makes the title bar of a window match the colours.
void applyTitleBar(HWND hwnd);

inline Gdiplus::Color color(COLORREF c) {
    return Gdiplus::Color(GetRValue(c), GetGValue(c), GetBValue(c));
}

inline HFONT createFont(int pixelHeight) {
    return CreateFontW(-pixelHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                       str::kFont);
}

inline std::wstring formatTime(int s) {
    wchar_t out[24];
    if (s >= 3600) swprintf(out, 24, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else swprintf(out, 24, L"%d:%02d", s / 60, s % 60);
    return out;
}

inline int scale(HWND hwnd, int v) { return MulDiv(v, GetDpiForWindow(hwnd), 96); }

inline void fill(HDC dc, const RECT& r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

// Handles WM_PAINT by drawing off screen first, so nothing flickers. `draw` gets the
// client area and the part of it that will be shown.
template <typename Draw>
void paintBuffered(HWND hwnd, Draw draw) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bitmap);
    const RECT& dirty = ps.rcPaint;
    draw(mem, rc, dirty);
    BitBlt(dc, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top, mem,
           dirty.left, dirty.top, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// A round icon button. `draw` works in 96 dpi units around the button's centre.
template <typename Draw>
void iconButton(Gdiplus::Graphics& g, const RECT& r, float s, bool hot, COLORREF c, Draw draw) {
    if (hot) {
        float d = 34 * s;
        Gdiplus::SolidBrush hover(color(colors.hover));
        g.FillEllipse(&hover, (r.left + r.right - d) / 2, (r.top + r.bottom - d) / 2, d, d);
    }
    Gdiplus::SolidBrush brush(color(c));
    Gdiplus::Pen pen(color(c), 1.7f);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::GraphicsState state = g.Save();
    g.TranslateTransform((r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f);
    g.ScaleTransform(s, s);
    draw(brush, pen);
    g.Restore(state);
}
}  // namespace theme
