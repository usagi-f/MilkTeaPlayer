// The dark control bar: buttons, seek bar and volume slider, drawn by hand.
#pragma once

#include <windows.h>

#include "player.h"

enum class BarAction { Play, Previous, Next, Open, Snapshot, Playlist, Settings, Fullscreen, Moved, VolumeSet };

// What the bar shows besides the player's own state.
struct BarState {
    bool canPrevious = false, canNext = false, playlistVisible = false;
    bool operator==(const BarState& o) const {
        return canPrevious == o.canPrevious && canNext == o.canNext &&
               playlistVisible == o.playlistVisible;
    }
};

class ControlBar {
public:
    static constexpr int kHeight = 76;  // at 96 dpi
    static constexpr int kFloatingWidth = 680;

    // Sends `actionMessage` with a BarAction to `owner` for what the bar can't do itself.
    static void registerClass(HINSTANCE instance);
    bool create(HWND owner, Player* player, UINT actionMessage, bool floating);

    HWND window() const { return hwnd_; }
    bool dragging() const { return drag_ != Part::None; }
    bool moving() const { return moving_; }
    // Size of the floating bar, which is drawn a little smaller than the docked one.
    SIZE floatingSize() const;
    void setState(const BarState& state);
    // Repaints what has changed since the last time.
    void refresh();

private:
    enum class Part { None, Play, Previous, Stop, Next, Open, Snapshot, Mute, Volume, Playlist, Settings, Fullscreen, Seek };

    struct Layout {
        RECT play, previous, stop, next, open, snapshot, mute, volume, percent, playlist, settings,
            fullscreen, seek, elapsed, total;
    };

    // Everything the picture depends on, as it was last drawn or is about to be.
    struct View {
        bool hasFile, hasVideo, paused, muted;
        int volume, seconds, total, seekX;
        Part hot, drag;
        BarState bar;
        bool operator==(const View& o) const;
    };

    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    Layout layout() const;
    View view() const;
    Part hitTest(POINT p) const;
    void dragTo(int x, bool finished);
    void click(Part part);
    void paint(HDC dc, const RECT& rc, const RECT& dirty);
    void setHot(Part part);
    void moveWithMouse();
    float unit() const;
    int px(int v) const;

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    Player* player_ = nullptr;
    UINT actionMessage_ = 0;
    Part hot_ = Part::None;
    Part pressed_ = Part::None;
    Part drag_ = Part::None;
    double dragPosition_ = 0;
    bool tracking_ = false;
    bool floating_ = false;
    bool moving_ = false;
    POINT grab_{};  // where the floating bar was taken hold of
    BarState state_;
    View shown_{};
};
