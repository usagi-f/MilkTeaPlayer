// The playlist: its items and the window that shows them. The window is a child
// that can be moved between the main window and a window of its own.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

enum class ListAction { Play, Add, ToggleDetached, Changed };

class Playlist {
public:
    static void registerClass(HINSTANCE instance);
    // Sends `actionMessage` with a ListAction (and an index for Play) to `owner`.
    bool create(HWND owner, UINT actionMessage);
    HWND window() const { return hwnd_; }
    void setDetached(bool detached);

    // Adds files and the media files inside folders. Returns the index of the
    // first new item, or -1 if there was nothing to add.
    int add(std::vector<std::wstring> paths);
    int count() const { return int(items_.size()); }
    unsigned id(int index) const { return items_[index].id; }  // stays the same when moved
    void setDuration(unsigned id, double seconds);
    const std::wstring& path(int index) const { return items_[index].path; }
    const std::wstring& name(int index) const { return items_[index].name; }

    int current() const { return current_; }
    void setCurrent(int index);
    void markCurrentFailed();
    // Index of the neighbouring item, or -1.
    int next() const;
    int previous() const;
    // What the play button should start when nothing is open, or -1.
    int startIndex() const;

private:
    struct Item {
        unsigned id = 0;
        double duration = 0;  // 0 while unknown
        std::wstring path, name;
        bool selected = false, failed = false, current = false;
    };
    enum class Part { None, Add, Detach, Row, Scrollbar };

    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT msg, WPARAM wp, LPARAM lp);
    bool onKeyDown(WPARAM key);
    void showMenu(POINT screen);
    void onButtonDown(POINT p, bool ctrl, bool shift);
    void onMouseMove(POINT p);
    void paint(HDC dc, const RECT& rc);

    int px(int v) const;
    int rowHeight() const;
    int headerHeight() const;
    int viewHeight() const;
    int maxScroll() const;
    RECT addButton() const;
    RECT detachButton() const;
    RECT thumb() const;
    Part hitTest(POINT p, int& row) const;
    void scrollTo(int y);
    void ensureVisible(int row);
    void selectOnly(int row);
    void selectRange(int from, int to);
    void removeSelected();
    void moveSelected(int before);
    void findCurrent();
    void changed();
    void send(ListAction action, int index = 0);

    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    UINT actionMessage_ = 0;
    std::vector<Item> items_;
    unsigned lastId_ = 0;
    int current_ = -1;
    int resume_ = 0;  // where to go on if the current item was removed
    int focus_ = -1;
    int anchor_ = -1;
    int scroll_ = 0;
    int wheelRemainder_ = 0;
    bool detached_ = false;
    bool tracking_ = false;
    Part hot_ = Part::None;
    Part pressed_ = Part::None;
    int pressedRow_ = -1;
    POINT pressedAt_{};
    int pressedScroll_ = 0;
    int dropRow_ = -1;  // insertion point while rows are dragged
};
