#include "toast.h"
#include "strings.h"

#include <algorithm>

namespace {

using namespace Gdiplus;

constexpr wchar_t kClassName[] = L"MilkTeaToast";
constexpr float kMargin = 16;
constexpr float kPadding = 14;
constexpr BYTE kPanelAlpha = 232;

void addRoundRect(GraphicsPath& path, float x, float y, float w, float h, float radius) {
    float d = std::min(radius * 2, std::min(w, h));
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

// The interface font, or its closest relative on a system without it.
const FontFamily& fontFamily() {
    // Never freed: GDI+ is already shut down when static objects are destroyed.
    static const FontFamily* const family = [] {
        for (const wchar_t* name : {str::kFont, L"Segoe UI"}) {
            auto* f = new FontFamily(name);
            if (f->IsAvailable()) return static_cast<const FontFamily*>(f);
            delete f;
        }
        return FontFamily::GenericSansSerif();
    }();
    return *family;
}

}  // namespace

void Toast::registerClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);
}

bool Toast::create(HWND owner, HWND area) {
    area_ = area;
    // Layered and transparent: blended with the picture, and clicks go through it.
    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                            kClassName, nullptr, WS_POPUP, 0, 0, 0, 0, owner, nullptr,
                            GetModuleHandleW(nullptr), nullptr);
    return hwnd_ != nullptr;
}

LRESULT CALLBACK Toast::windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_TIMER) {
        KillTimer(hwnd, wp);
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    }
    // Restoring the main window would bring back a message whose time is over.
    if (msg == WM_SHOWWINDOW && lp == SW_PARENTOPENING) return 0;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Toast::place() {
    if (!hwnd_ || !IsWindowVisible(hwnd_)) return;
    POINT p{theme::scale(area_, int(kMargin)), theme::scale(area_, int(kMargin))};
    ClientToScreen(area_, &p);
    SetWindowPos(hwnd_, nullptr, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

float Toast::availableWidth() const {
    RECT rc;
    GetClientRect(area_, &rc);
    return rc.right * 96.0f / GetDpiForWindow(area_) - 2 * kMargin;
}

template <typename Draw>
void Toast::show(float width, float height, UINT milliseconds, Draw draw) {
    if (!hwnd_ || !IsWindowVisible(area_) || IsIconic(GetAncestor(area_, GA_ROOT))) return;
    const float s = GetDpiForWindow(area_) / 96.0f;
    SIZE size{LONG(width * s + 0.5f), LONG(height * s + 0.5f)};
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size.cx, -size.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (bitmap) {
        HGDIOBJ old = SelectObject(dc, bitmap);
        {
            Bitmap canvas(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB,
                          static_cast<BYTE*>(bits));
            Graphics g(&canvas);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            g.ScaleTransform(s, s);
            GraphicsPath panel;
            addRoundRect(panel, 0, 0, width, height, 10);
            COLORREF c = theme::colors.bar;
            SolidBrush brush(Color(kPanelAlpha, GetRValue(c), GetGValue(c), GetBValue(c)));
            g.FillPath(&brush, &panel);
            draw(g);
        }
        POINT at{theme::scale(area_, int(kMargin)), theme::scale(area_, int(kMargin))}, from{};
        ClientToScreen(area_, &at);
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screen, &at, &size, dc, &from, 0, &blend, ULW_ALPHA);
        SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SetTimer(hwnd_, 1, milliseconds, nullptr);
        SelectObject(dc, old);
        DeleteObject(bitmap);
    }
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

void Toast::showVolume(int percent, int maximum, bool muted) {
    constexpr float width = 212, height = 62;
    show(width, height, 1200, [&](Graphics& g) {
        Font label(&fontFamily(), 14, FontStyleRegular, UnitPixel);
        Font number(&fontFamily(), 22, FontStyleRegular, UnitPixel);
        SolidBrush dim(theme::color(theme::colors.dim));
        SolidBrush text(theme::color(percent > 100 && !muted ? theme::colors.boost
                                                             : theme::colors.text));
        StringFormat format;
        format.SetLineAlignment(StringAlignmentCenter);
        RectF row(kPadding - 2, 7, width - 2 * kPadding + 4, 32);
        g.DrawString(muted ? str::kMuted : str::kVolume, -1, &label, row, &format, &dim);
        format.SetAlignment(StringAlignmentFar);
        g.DrawString((std::to_wstring(percent) + L"%").c_str(), -1, &number, row, &format,
                     muted ? &dim : &text);

        const float x = kPadding, y = 45, w = width - 2 * kPadding, h = 5;
        auto bar = [&](float length, COLORREF c) {
            if (length < 1) return;
            GraphicsPath path;
            addRoundRect(path, x, y, std::max(length, h), h, h / 2);
            SolidBrush brush(theme::color(c));
            g.FillPath(&brush, &path);
        };
        bar(w, theme::colors.track);
        if (muted) return;
        float level = w * percent / maximum, normal = w * 100 / maximum;
        if (percent > 100) bar(level, theme::colors.boost);
        bar(std::min(level, normal), theme::colors.accent);
    });
}

void Toast::showText(const std::wstring& title, const std::wstring& detail, COLORREF titleColor,
                     std::shared_ptr<Bitmap> picture) {
    float pictureWidth = 0, pictureHeight = 0;
    if (picture) {
        pictureWidth = 144;
        pictureHeight = pictureWidth * picture->GetHeight() / picture->GetWidth();
        if (pictureHeight > 108) {
            pictureWidth *= 108 / pictureHeight;
            pictureHeight = 108;
        }
    }
    const float left = kPadding + (picture ? pictureWidth + 12 : 0);
    float textWidth = std::clamp(availableWidth() - left - kPadding, 120.0f, 340.0f);
    Font titleFont(&fontFamily(), 15, FontStyleRegular, UnitPixel);
    Font detailFont(&fontFamily(), 13, FontStyleRegular, UnitPixel);
    StringFormat format;
    format.SetTrimming(StringTrimmingEllipsisPath);  // keeps the file name readable
    RectF measured, measuredTitle;
    {
        HDC screen = GetDC(nullptr);
        Graphics g(screen);
        g.SetPageUnit(UnitPixel);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.MeasureString(detail.c_str(), -1, &detailFont, RectF(0, 0, textWidth, 72), &format,
                        &measured);
        g.MeasureString(title.c_str(), -1, &titleFont, RectF(0, 0, textWidth, 24), &format,
                        &measuredTitle);
        ReleaseDC(nullptr, screen);
    }
    textWidth = std::min(textWidth, std::max(measured.Width, measuredTitle.Width) + 2);
    const float textHeight = 26 + measured.Height;
    const float inner = std::max(textHeight, pictureHeight);
    show(left + textWidth + kPadding, inner + 2 * kPadding, 3500, [&](Graphics& g) {
        if (picture) {
            RectF r(kPadding, kPadding + (inner - pictureHeight) / 2, pictureWidth, pictureHeight);
            ImageAttributes edges;  // without this the scaled edges turn translucent
            edges.SetWrapMode(WrapModeTileFlipXY);
            g.DrawImage(picture.get(), r, 0, 0, float(picture->GetWidth()),
                        float(picture->GetHeight()), UnitPixel, &edges);
        }
        SolidBrush titleBrush(theme::color(titleColor));
        SolidBrush detailBrush(theme::color(theme::colors.dim));
        const float y = kPadding + (inner - textHeight) / 2;
        g.DrawString(title.c_str(), -1, &titleFont, RectF(left, y, textWidth, 24), &format,
                     &titleBrush);
        g.DrawString(detail.c_str(), -1, &detailFont,
                     RectF(left, y + 26, textWidth, measured.Height + 1), &format, &detailBrush);
    });
}

void Toast::showSnapshot(std::shared_ptr<Bitmap> thumbnail, const std::wstring& path) {
    showText(str::kSnapshotSaved, path, theme::colors.text, std::move(thumbnail));
}

void Toast::showError(const std::wstring& title, const std::wstring& detail) {
    showText(title, detail, theme::colors.boost, nullptr);
}
