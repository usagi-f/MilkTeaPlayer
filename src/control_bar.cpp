#include "control_bar.h"

#include <windowsx.h>
#include <dwmapi.h>

#include <algorithm>
#include <utility>

#include "theme.h"

namespace {

constexpr wchar_t kClassName[] = L"MilkTeaControlBar";
constexpr float kFloatingScale = 0.86f;
constexpr DWORD kCornerPreference = 33;  // DWMWA_WINDOW_CORNER_PREFERENCE, Windows 11

using theme::color;

void fillRound(Gdiplus::Graphics& g, COLORREF c, float x, float y, float w, float h) {
    if (w <= 0) return;
    float d = std::min(w, h);
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, d, d, 90, 180);
    path.AddArc(x + w - d, y, d, d, 270, 180);
    path.CloseFigure();
    Gdiplus::SolidBrush brush(color(c));
    g.FillPath(&brush, &path);
}

}  // namespace

bool ControlBar::View::operator==(const View& o) const {
    return hasFile == o.hasFile && hasVideo == o.hasVideo && paused == o.paused && muted == o.muted && volume == o.volume &&
           seconds == o.seconds && total == o.total && seekX == o.seekX && hot == o.hot &&
           drag == o.drag && bar == o.bar;
}

void ControlBar::registerClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);
}

bool ControlBar::create(HWND owner, Player* player, UINT actionMessage, bool floating) {
    owner_ = owner;
    player_ = player;
    actionMessage_ = actionMessage;
    floating_ = floating;
    CreateWindowExW(floating ? WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW : 0, kClassName, nullptr,
                    floating ? WS_POPUP : WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 0, 0, 0, 0,
                    owner, nullptr, GetModuleHandleW(nullptr), this);
    if (floating) {
        int round = 2;  // DWMWCP_ROUND; older versions ignore it
        DwmSetWindowAttribute(hwnd_, kCornerPreference, &round, sizeof round);
    }
    return hwnd_ != nullptr;
}

float ControlBar::unit() const {
    return GetDpiForWindow(hwnd_) / 96.0f * (floating_ ? kFloatingScale : 1.0f);
}

int ControlBar::px(int v) const { return int(v * unit() + 0.5f); }

SIZE ControlBar::floatingSize() const { return {px(kFloatingWidth), px(kHeight)}; }

void ControlBar::moveWithMouse() {
    POINT p;
    GetCursorPos(&p);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    GetMonitorInfoW(MonitorFromWindow(owner_, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT& m = monitor.rcMonitor;
    SIZE size = floatingSize();
    int x = std::clamp<int>(p.x - grab_.x, m.left, std::max(m.left, m.right - size.cx));
    int y = std::clamp<int>(p.y - grab_.y, m.top, std::max(m.top, m.bottom - size.cy));
    SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void ControlBar::setState(const BarState& state) {
    state_ = state;
    refresh();
}

ControlBar::Layout ControlBar::layout() const {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    auto box = [this](int left, int width, int top, int height) {
        return RECT{left, px(top), left + px(width), px(top + height)};
    };
    Layout l;
    int w = rc.right;
    l.elapsed = box(px(8), 56, 6, 24);
    l.total = box(w - px(64), 56, 6, 24);
    l.seek = {l.elapsed.right + px(8), px(6), l.total.left - px(8), px(30)};
    l.play = box(px(8), 40, 32, 38);
    l.previous = box(px(50), 36, 32, 38);
    l.stop = box(px(88), 36, 32, 38);
    l.next = box(px(126), 36, 32, 38);
    l.open = box(px(164), 36, 32, 38);
    l.snapshot = box(px(202), 36, 32, 38);
    l.fullscreen = box(w - px(44), 36, 32, 38);
    l.settings = box(w - px(82), 36, 32, 38);
    l.playlist = box(w - px(120), 36, 32, 38);
    l.percent = box(w - px(172), 44, 32, 38);
    l.volume = box(w - px(296), 120, 32, 38);
    l.mute = box(w - px(336), 36, 32, 38);
    return l;
}

ControlBar::View ControlBar::view() const {
    Layout l = layout();
    double position = drag_ == Part::Seek ? dragPosition_ : player_->position();
    double total = player_->duration();
    double ratio = total > 0 ? std::clamp(position / total, 0.0, 1.0) : 0;
    int width = std::max(0L, l.seek.right - l.seek.left);
    return {player_->hasFile(), player_->hasVideo(), player_->paused(), player_->muted(), player_->volume(),
            std::max(0, int(position)), int(total), int(ratio * width), hot_, drag_, state_};
}

void ControlBar::refresh() {
    if (!IsWindowVisible(hwnd_)) return;
    const View before = std::exchange(shown_, view());
    if (shown_ == before) return;
    View progressOnly = before;
    progressOnly.seconds = shown_.seconds;
    progressOnly.seekX = shown_.seekX;
    if (!(shown_ == progressOnly)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    // While playing, this happens many times a second, so only what moved is repainted.
    const Layout l = layout();
    if (shown_.seconds != before.seconds) InvalidateRect(hwnd_, &l.elapsed, FALSE);
    if (shown_.seekX != before.seekX) {
        const int margin = px(8);  // the knob and the round end of the line
        RECT moved{l.seek.left + std::min(shown_.seekX, before.seekX) - margin, l.seek.top,
                   l.seek.left + std::max(shown_.seekX, before.seekX) + margin, l.seek.bottom};
        InvalidateRect(hwnd_, &moved, FALSE);
    }
}

ControlBar::Part ControlBar::hitTest(POINT p) const {
    Layout l = layout();
    const std::pair<const RECT*, Part> parts[] = {
        {&l.play, Part::Play},   {&l.stop, Part::Stop},
        {&l.open, Part::Open},   {&l.mute, Part::Mute},
        {&l.volume, Part::Volume}, {&l.fullscreen, Part::Fullscreen},
        {&l.seek, Part::Seek},   {&l.previous, Part::Previous},
        {&l.next, Part::Next},   {&l.playlist, Part::Playlist},
        {&l.snapshot, Part::Snapshot}, {&l.settings, Part::Settings},
    };
    for (auto& [rect, part] : parts)
        if (PtInRect(rect, p)) return part;
    return Part::None;
}

void ControlBar::setHot(Part part) {
    hot_ = part;
    refresh();
}

void ControlBar::dragTo(int x, bool finished) {
    Layout l = layout();
    const RECT& r = drag_ == Part::Seek ? l.seek : l.volume;
    double ratio = std::clamp(double(x - r.left) / std::max(1L, r.right - r.left), 0.0, 1.0);
    if (drag_ == Part::Seek) {
        dragPosition_ = ratio * player_->duration();
        player_->seekTo(dragPosition_, finished);
    } else if (!finished) {
        int v = int(ratio * Player::kMaxVolume + 0.5);
        if (v >= 97 && v <= 103) v = 100;  // easy to find the normal level again
        if (v == player_->volume()) return;
        player_->setVolume(v);
        PostMessageW(owner_, actionMessage_, WPARAM(BarAction::VolumeSet), 0);
    }
}

void ControlBar::click(Part part) {
    auto send = [this](BarAction a) { PostMessageW(owner_, actionMessage_, WPARAM(a), 0); };
    switch (part) {
    case Part::Play: send(BarAction::Play); break;
    case Part::Stop: player_->stop(); break;
    case Part::Previous: send(BarAction::Previous); break;
    case Part::Next: send(BarAction::Next); break;
    case Part::Open: send(BarAction::Open); break;
    case Part::Snapshot: send(BarAction::Snapshot); break;
    case Part::Mute: player_->toggleMute(); break;
    case Part::Playlist: send(BarAction::Playlist); break;
    case Part::Settings: send(BarAction::Settings); break;
    case Part::Fullscreen: send(BarAction::Fullscreen); break;
    default: break;
    }
}

LRESULT CALLBACK ControlBar::windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<ControlBar*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<ControlBar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ControlBar::handle(UINT msg, WPARAM wp, LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg) {
    case WM_PAINT:
        theme::paintBuffered(hwnd_, [this](HDC dc, const RECT& rc, const RECT& dirty) {
            if (EqualRect(&rc, &dirty)) shown_ = view();
            paint(dc, rc, dirty);
        });
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        Part part = hitTest(p);
        SetCapture(hwnd_);
        if (part == Part::Volume || (part == Part::Seek && player_->duration() > 0)) {
            drag_ = part;
            dragTo(p.x, false);
        } else if (floating_ && part == Part::None) {
            moving_ = true;
            grab_ = p;
        } else {
            pressed_ = part;
        }
        refresh();
        return 0;
    }
    case WM_SETCURSOR: {
        POINT at;
        GetCursorPos(&at);
        ScreenToClient(hwnd_, &at);
        if (!floating_ || (!moving_ && hitTest(at) != Part::None)) break;
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32646)));  // IDC_SIZEALL
        return TRUE;
    }
    case WM_MOUSEMOVE:
        if (moving_) {
            moveWithMouse();
            return 0;
        }
        if (!tracking_) {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
            tracking_ = TrackMouseEvent(&t);
        }
        if (drag_ != Part::None) dragTo(p.x, false);
        setHot(drag_ != Part::None ? drag_ : hitTest(p));
        return 0;
    case WM_MOUSELEAVE:
        tracking_ = false;
        setHot(Part::None);
        return 0;
    case WM_LBUTTONUP: {
        Part pressed = std::exchange(pressed_, Part::None);
        if (drag_ != Part::None) dragTo(p.x, true);
        if (moving_) moveWithMouse();
        ReleaseCapture();
        if (pressed != Part::None && pressed == hitTest(p)) click(pressed);
        refresh();
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (std::exchange(moving_, false))
            PostMessageW(owner_, actionMessage_, WPARAM(BarAction::Moved), 0);
        drag_ = pressed_ = Part::None;
        refresh();
        return 0;
    case WM_CONTEXTMENU:  // the floating bar has no parent that would get it
    case WM_MOUSEWHEEL:
        return SendMessageW(owner_, msg, wp, lp);
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

// Draws at least everything that touches `dirty`, as described by `shown_`.
void ControlBar::paint(HDC dc, const RECT& rc, const RECT& dirty) {
    using namespace Gdiplus;
    const View& v = shown_;
    const Layout l = layout();
    theme::fill(dc, rc, floating_ ? theme::colors.track : theme::colors.bar);
    if (floating_) {  // leaves a thin outline that sets it off from the picture
        RECT inside = rc;
        InflateRect(&inside, -1, -1);
        theme::fill(dc, inside, theme::colors.bar);
    }

    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const float s = unit();

    auto needed = [&dirty](const RECT& r) {
        RECT common;
        return IntersectRect(&common, &r, &dirty) != FALSE;
    };
    auto button = [&](const RECT& r, Part part, bool enabled, auto draw) {
        if (!needed(r)) return;
        COLORREF c = !enabled                                              ? theme::colors.track
                     : part == Part::Playlist && v.bar.playlistVisible ? theme::colors.accent
                                                                       : theme::colors.text;
        theme::iconButton(g, r, s, enabled && v.hot == part, c, draw);
    };
    button(l.play, Part::Play, true, [&](Brush& b, Pen&) {
        if (v.hasFile && !v.paused) {
            g.FillRectangle(&b, -6.0f, -8.0f, 4.5f, 16.0f);
            g.FillRectangle(&b, 1.5f, -8.0f, 4.5f, 16.0f);
        } else {
            PointF t[] = {{-5, -9}, {9, 0}, {-5, 9}};
            g.FillPolygon(&b, t, 3);
        }
    });
    button(l.stop, Part::Stop, v.hasFile,
           [&](Brush& b, Pen&) { g.FillRectangle(&b, -6.5f, -6.5f, 13.0f, 13.0f); });
    auto skip = [&](Brush& b, float dir) {
        PointF t[] = {{-6 * dir, -7}, {4 * dir, 0}, {-6 * dir, 7}};
        g.FillPolygon(&b, t, 3);
        g.FillRectangle(&b, dir > 0 ? 4.0f : -6.5f, -7.0f, 2.5f, 14.0f);
    };
    button(l.previous, Part::Previous, v.bar.canPrevious, [&](Brush& b, Pen&) { skip(b, -1); });
    button(l.next, Part::Next, v.bar.canNext, [&](Brush& b, Pen&) { skip(b, 1); });
    button(l.playlist, Part::Playlist, true, [&](Brush& b, Pen& p) {
        for (float y : {-6.0f, 0.0f, 6.0f}) {
            g.FillEllipse(&b, -9.0f, y - 1.5f, 3.0f, 3.0f);
            g.DrawLine(&p, -3.5f, y, 9.0f, y);
        }
    });
    button(l.open, Part::Open, true, [&](Brush&, Pen& p) {
        PointF folder[] = {{-8, 6.5f}, {-8, -6.5f}, {-2.5f, -6.5f}, {-0.5f, -4}, {8, -4}, {8, 6.5f}};
        g.DrawPolygon(&p, folder, 6);
        g.DrawLine(&p, -8.0f, -0.5f, 8.0f, -0.5f);
    });
    button(l.snapshot, Part::Snapshot, v.hasVideo, [&](Brush&, Pen& p) {
        PointF camera[] = {{-9, 6.5f}, {-9, -4.5f}, {-4.5f, -4.5f}, {-3, -7}, {3, -7},
                           {4.5f, -4.5f}, {9, -4.5f}, {9, 6.5f}};
        g.DrawPolygon(&p, camera, 8);
        g.DrawEllipse(&p, -3.5f, -2.5f, 7.0f, 7.0f);
    });
    button(l.mute, Part::Mute, true, [&](Brush& b, Pen& p) {
        PointF speaker[] = {{-9, -3}, {-5, -3}, {0, -7.5f}, {0, 7.5f}, {-5, 3}, {-9, 3}};
        g.FillPolygon(&b, speaker, 6);
        if (v.muted || v.volume == 0) {
            g.DrawLine(&p, 3.5f, -3.0f, 9.5f, 3.0f);
            g.DrawLine(&p, 3.5f, 3.0f, 9.5f, -3.0f);
        } else {
            g.DrawArc(&p, -3.0f, -4.0f, 8.0f, 8.0f, -50.0f, 100.0f);
            if (v.volume > 50) g.DrawArc(&p, -5.5f, -7.5f, 15.0f, 15.0f, -50.0f, 100.0f);
        }
    });
    button(l.settings, Part::Settings, true, [&](Brush&, Pen& p) {
        GraphicsState teeth = g.Save();
        p.SetWidth(2.6f);
        g.DrawEllipse(&p, -4.8f, -4.8f, 9.6f, 9.6f);
        p.SetWidth(3.2f);
        for (int i = 0; i < 8; ++i) {
            g.DrawLine(&p, 0.0f, -5.5f, 0.0f, -8.6f);
            g.RotateTransform(45);
        }
        g.Restore(teeth);
    });
    button(l.fullscreen, Part::Fullscreen, true, [&](Brush&, Pen& p) {
        for (float x : {-1.0f, 1.0f})
            for (float y : {-1.0f, 1.0f}) {
                PointF corner[] = {{3 * x, 7 * y}, {8 * x, 7 * y}, {8 * x, 2.5f * y}};
                g.DrawLines(&p, corner, 3);
            }
    });

    const float track = 4 * s;
    auto knob = [&](float x, float y, COLORREF c) {
        float d = 12 * s;
        SolidBrush brush(color(c));
        g.FillEllipse(&brush, x - d / 2, y - d / 2, d, d);
    };

    if (needed(l.seek)) {
        float seekY = (l.seek.top + l.seek.bottom) / 2.0f;
        float seekX = float(l.seek.left);
        fillRound(g, theme::colors.track, seekX, seekY - track / 2, float(l.seek.right - l.seek.left), track);
        if (v.total > 0) {
            fillRound(g, theme::colors.accent, seekX, seekY - track / 2, float(v.seekX), track);
            if (v.hot == Part::Seek || v.drag == Part::Seek)
                knob(seekX + v.seekX, seekY, theme::colors.text);
        }
    }

    if (needed(l.volume)) {
        float volY = (l.volume.top + l.volume.bottom) / 2.0f;
        float volX = float(l.volume.left);
        float volW = float(l.volume.right - l.volume.left);
        float level = volW * v.volume / Player::kMaxVolume;
        fillRound(g, theme::colors.track, volX, volY - track / 2, volW, track);
        if (!v.muted) {
            if (v.volume > 100) fillRound(g, theme::colors.boost, volX, volY - track / 2, level, track);
            fillRound(g, theme::colors.accent, volX, volY - track / 2, std::min(level, volW / 2), track);
        }
        SolidBrush tick(color(theme::colors.dim));
        g.FillRectangle(&tick, volX + volW / 2 - s / 2, volY + 7 * s, s, 4 * s);  // 100% mark
        knob(volX + level, volY, v.muted ? theme::colors.dim : theme::colors.text);
    }
    g.Flush(FlushIntentionSync);

    HFONT font = theme::createFont(px(13));
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    auto text = [&](RECT r, const std::wstring& t, COLORREF c, UINT align) {
        if (!needed(r)) return;
        SetTextColor(dc, c);
        DrawTextW(dc, t.c_str(), -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    };
    text(l.elapsed, theme::formatTime(v.seconds), v.hasFile ? theme::colors.text : theme::colors.dim, DT_RIGHT);
    text(l.total, theme::formatTime(v.total), theme::colors.dim, DT_LEFT);
    text(l.percent, std::to_wstring(v.volume) + L"%",
         v.muted ? theme::colors.dim : v.volume > 100 ? theme::colors.boost : theme::colors.text, DT_RIGHT);
    SelectObject(dc, oldFont);
    DeleteObject(font);
}
