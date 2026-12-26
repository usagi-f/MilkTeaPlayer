#include "playlist.h"

#include <windowsx.h>
#include <shlwapi.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <utility>

#include "media_types.h"
#include "strings.h"
#include "theme.h"

namespace {

constexpr wchar_t kClassName[] = L"MilkTeaPlaylist";
constexpr int kHeader = 40;
constexpr int kRow = 28;
constexpr int kScrollbar = 12;

bool isMedia(const wchar_t* name) {
    const wchar_t* extension = PathFindExtensionW(name);
    auto matches = [extension](const wchar_t* e) { return _wcsicmp(extension, e) == 0; };
    return std::any_of(std::begin(kVideoTypes), std::end(kVideoTypes), matches) ||
           std::any_of(std::begin(kAudioTypes), std::end(kAudioTypes), matches);
}

void sortNaturally(std::vector<std::wstring>& paths) {
    std::sort(paths.begin(), paths.end(), [](const std::wstring& a, const std::wstring& b) {
        return StrCmpLogicalW(a.c_str(), b.c_str()) < 0;
    });
}

void collectFolder(const std::wstring& folder, std::vector<std::wstring>& out) {
    std::vector<std::wstring> files, folders;
    WIN32_FIND_DATAW found;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring name = found.cFileName;
        if (name == L"." || name == L"..") continue;
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            if (isMedia(found.cFileName)) files.push_back(folder + L"\\" + name);
        } else if (!(found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            folders.push_back(folder + L"\\" + name);  // links could lead back here
        }
    } while (FindNextFileW(h, &found));
    FindClose(h);
    sortNaturally(files);
    sortNaturally(folders);
    out.insert(out.end(), files.begin(), files.end());
    for (auto& f : folders) collectFolder(f, out);
}

}  // namespace

void Playlist::registerClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);
}

bool Playlist::create(HWND owner, UINT actionMessage) {
    owner_ = owner;
    actionMessage_ = actionMessage;
    CreateWindowExW(0, kClassName, nullptr, WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, owner, nullptr,
                    GetModuleHandleW(nullptr), this);
    return hwnd_ != nullptr;
}

void Playlist::setDetached(bool detached) {
    detached_ = detached;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

int Playlist::add(std::vector<std::wstring> paths) {
    sortNaturally(paths);
    std::vector<std::wstring> files;
    for (auto& p : paths) {
        DWORD attributes = GetFileAttributesW(p.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY))
            collectFolder(p, files);
        else
            files.push_back(p);
    }
    if (files.empty()) return -1;
    int first = count();
    for (auto& f : files) {
        Item item;
        item.id = ++lastId_;
        item.name = f.substr(f.find_last_of(L"\\/") + 1);
        item.path = std::move(f);
        items_.push_back(std::move(item));
    }
    changed();
    return first;
}

void Playlist::setCurrent(int index) {
    for (int i = 0; i < count(); ++i) items_[i].current = i == index;
    if (index >= 0) items_[index].failed = false;
    current_ = index;
    if (index >= 0) ensureVisible(index);
    changed();
}

void Playlist::setDuration(unsigned id, double seconds) {
    for (Item& i : items_) {
        if (i.id != id) continue;
        if (int(i.duration) != int(seconds)) InvalidateRect(hwnd_, nullptr, FALSE);
        i.duration = seconds;
        return;
    }
}

void Playlist::markCurrentFailed() {
    if (current_ >= 0) items_[current_].failed = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

int Playlist::next() const {
    int i = current_ >= 0 ? current_ + 1 : resume_;
    return i < count() ? i : -1;
}

int Playlist::previous() const { return (current_ >= 0 ? current_ : resume_) - 1; }

int Playlist::startIndex() const {
    if (focus_ >= 0 && items_[focus_].selected) return focus_;
    if (current_ >= 0) return current_;
    return items_.empty() ? -1 : std::min(resume_, count() - 1);
}

void Playlist::findCurrent() {
    current_ = -1;
    for (int i = 0; i < count(); ++i)
        if (items_[i].current) current_ = i;
}

void Playlist::changed() {
    scroll_ = std::clamp(scroll_, 0, maxScroll());
    InvalidateRect(hwnd_, nullptr, FALSE);
    send(ListAction::Changed);
}

void Playlist::send(ListAction action, int index) {
    PostMessageW(owner_, actionMessage_, WPARAM(action), index);
}

int Playlist::px(int v) const { return theme::scale(hwnd_, v); }
int Playlist::rowHeight() const { return px(kRow); }
int Playlist::headerHeight() const { return px(kHeader); }

int Playlist::viewHeight() const {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    return std::max(0, int(rc.bottom) - headerHeight());
}

int Playlist::maxScroll() const { return std::max(0, count() * rowHeight() - viewHeight()); }

RECT Playlist::detachButton() const {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    return {rc.right - px(40), px(2), rc.right - px(4), px(38)};
}

RECT Playlist::addButton() const {
    RECT r = detachButton();
    OffsetRect(&r, -px(38), 0);
    return r;
}

RECT Playlist::thumb() const {
    if (maxScroll() == 0) return {};
    RECT rc;
    GetClientRect(hwnd_, &rc);
    int view = viewHeight();
    int height = std::min(view, std::max(px(24), MulDiv(view, view, count() * rowHeight())));
    int top = headerHeight() + MulDiv(view - height, scroll_, maxScroll());
    return {rc.right - px(kScrollbar), top, rc.right, top + height};
}

Playlist::Part Playlist::hitTest(POINT p, int& row) const {
    row = -1;
    RECT rc, add = addButton(), detach = detachButton();
    GetClientRect(hwnd_, &rc);
    if (PtInRect(&add, p)) return Part::Add;
    if (PtInRect(&detach, p)) return Part::Detach;
    if (p.y < headerHeight() || !PtInRect(&rc, p)) return Part::None;
    if (maxScroll() > 0 && p.x >= rc.right - px(kScrollbar)) return Part::Scrollbar;
    int i = (p.y - headerHeight() + scroll_) / rowHeight();
    if (i >= count()) return Part::None;
    row = i;
    return Part::Row;
}

void Playlist::scrollTo(int y) {
    y = std::clamp(y, 0, maxScroll());
    if (y == scroll_) return;
    scroll_ = y;
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Playlist::ensureVisible(int row) {
    int top = row * rowHeight();
    if (top < scroll_) scrollTo(top);
    else if (top + rowHeight() > scroll_ + viewHeight()) scrollTo(top + rowHeight() - viewHeight());
}

void Playlist::selectOnly(int row) {
    selectRange(row, row);
    anchor_ = row;
}

void Playlist::selectRange(int from, int to) {
    auto [low, high] = std::minmax(from, to);
    for (int i = 0; i < count(); ++i) items_[i].selected = i >= low && i <= high;
    focus_ = to;
    if (to >= 0) ensureVisible(to);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Playlist::removeSelected() {
    auto selected = [](const Item& i) { return i.selected; };
    int first = int(std::find_if(items_.begin(), items_.end(), selected) - items_.begin());
    if (first == count()) return;
    int position = current_ >= 0 ? current_ : resume_;
    resume_ = position - int(std::count_if(items_.begin(), items_.begin() + position, selected));
    items_.erase(std::remove_if(items_.begin(), items_.end(), selected), items_.end());
    findCurrent();
    selectOnly(std::min(first, count() - 1));
    changed();
}

void Playlist::moveSelected(int before) {
    auto selected = [](const Item& i) { return i.selected; };
    auto middle = items_.begin() + before;
    auto first = std::stable_partition(items_.begin(), middle,
                                       [&](const Item& i) { return !selected(i); });
    std::stable_partition(middle, items_.end(), selected);
    findCurrent();
    anchor_ = focus_ = int(first - items_.begin());
    changed();
}

bool Playlist::onKeyDown(WPARAM key) {
    bool ctrl = GetKeyState(VK_CONTROL) < 0;
    bool shift = GetKeyState(VK_SHIFT) < 0;
    int page = std::max(1, viewHeight() / rowHeight() - 1);
    int target;
    switch (key) {
    case VK_UP: target = focus_ - 1; break;
    case VK_DOWN: target = focus_ + 1; break;
    case VK_PRIOR: target = focus_ - page; break;
    case VK_NEXT: target = focus_ + page; break;
    case VK_HOME: target = 0; break;
    case VK_END: target = count() - 1; break;
    case VK_RETURN:
        if (focus_ >= 0) send(ListAction::Play, focus_);
        return true;
    case VK_DELETE: removeSelected(); return true;
    case 'A':
        if (!ctrl) return false;
        for (Item& i : items_) i.selected = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    default: return false;
    }
    if (items_.empty()) return true;
    target = std::clamp(target, 0, count() - 1);
    if (shift && anchor_ >= 0) selectRange(anchor_, target);
    else selectOnly(target);
    return true;
}

void Playlist::showMenu(POINT screen) {
    SetFocus(hwnd_);
    if (screen.x == -1 && screen.y == -1) {  // opened with the keyboard
        int row = std::max(0, focus_);
        screen = {px(24), headerHeight() + (row + 1) * rowHeight() - scroll_};
        ClientToScreen(hwnd_, &screen);
    } else {
        POINT p = screen;
        ScreenToClient(hwnd_, &p);
        int row;
        if (hitTest(p, row) == Part::Row && !items_[row].selected) selectOnly(row);
        else if (row < 0) selectOnly(-1);
    }
    bool any = std::any_of(items_.begin(), items_.end(), [](const Item& i) { return i.selected; });
    enum { kPlay = 1, kRemove, kSelectAll, kAdd, kDetach };
    HMENU menu = CreatePopupMenu();
    UINT forSelection = any ? MF_STRING : MF_STRING | MF_GRAYED;
    AppendMenuW(menu, forSelection, kPlay, str::kPlayItem);
    AppendMenuW(menu, forSelection, kRemove, str::kRemoveItem);
    AppendMenuW(menu, items_.empty() ? MF_STRING | MF_GRAYED : MF_STRING, kSelectAll,
                str::kSelectAll);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kAdd, str::kAddFiles);
    AppendMenuW(menu, MF_STRING, kDetach,
                detached_ ? str::kAttach : str::kDetach);
    int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screen.x, screen.y, 0,
                                hwnd_, nullptr);
    DestroyMenu(menu);
    switch (chosen) {
    case kPlay:
        // The list may have changed while the menu was open.
        for (int i = 0; i < count(); ++i)
            if (items_[i].selected) return send(ListAction::Play, i);
        break;
    case kRemove: removeSelected(); break;
    case kSelectAll: selectRange(0, count() - 1); break;
    case kAdd: send(ListAction::Add); break;
    case kDetach: send(ListAction::ToggleDetached); break;
    }
}

void Playlist::onButtonDown(POINT p, bool ctrl, bool shift) {
    SetFocus(hwnd_);
    SetCapture(hwnd_);
    int row;
    pressed_ = hitTest(p, row);
    pressedRow_ = row;
    pressedAt_ = p;
    pressedScroll_ = scroll_;
    if (pressed_ == Part::Scrollbar) {
        RECT t = thumb();
        if (p.y < t.top || p.y >= t.bottom) {  // beside the thumb: go one page
            scrollTo(scroll_ + (p.y < t.top ? -viewHeight() : viewHeight()));
            pressed_ = Part::None;
        }
    } else if (pressed_ == Part::Row) {
        if (shift && anchor_ >= 0) {
            selectRange(anchor_, row);
        } else if (ctrl) {
            items_[row].selected = !items_[row].selected;
            anchor_ = focus_ = row;
        } else if (!items_[row].selected) {
            selectOnly(row);  // a selected row may be the start of a drag
        }
    } else if (pressed_ == Part::None) {
        selectOnly(-1);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void Playlist::onMouseMove(POINT p) {
    if (!tracking_) {
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
        tracking_ = TrackMouseEvent(&t);
    }
    if (pressed_ == Part::Scrollbar) {
        RECT t = thumb();
        int range = viewHeight() - int(t.bottom - t.top);
        if (range > 0) scrollTo(pressedScroll_ + MulDiv(p.y - pressedAt_.y, maxScroll(), range));
    } else if (pressed_ == Part::Row && items_[pressedRow_].selected &&
               (dropRow_ >= 0 || std::abs(p.y - pressedAt_.y) > GetSystemMetrics(SM_CYDRAG))) {
        if (p.y < headerHeight()) scrollTo(scroll_ - rowHeight());
        if (p.y > headerHeight() + viewHeight()) scrollTo(scroll_ + rowHeight());
        int y = p.y - headerHeight() + scroll_ + rowHeight() / 2;
        dropRow_ = std::clamp(y / rowHeight(), 0, count());
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    int row;
    Part hot = pressed_ == Part::None ? hitTest(p, row) : pressed_;
    if (hot != hot_) {
        hot_ = hot;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

LRESULT CALLBACK Playlist::windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<Playlist*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Playlist*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->handle(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT Playlist::handle(UINT msg, WPARAM wp, LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    switch (msg) {
    case WM_PAINT:
        theme::paintBuffered(hwnd_, [this](HDC dc, const RECT& rc, const RECT&) { paint(dc, rc); });
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        scroll_ = std::clamp(scroll_, 0, maxScroll());
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_KEYDOWN:
        // Playback keys keep working while the list has the focus.
        return onKeyDown(wp) ? 0 : SendMessageW(owner_, msg, wp, lp);
    case WM_CONTEXTMENU:
        showMenu(p);
        return 0;
    case WM_LBUTTONDOWN:
        onButtonDown(p, wp & MK_CONTROL, wp & MK_SHIFT);
        return 0;
    case WM_LBUTTONDBLCLK: {
        int row;
        if (hitTest(p, row) == Part::Row) send(ListAction::Play, row);
        else onButtonDown(p, false, false);  // quick clicks on a button all count
        return 0;
    }
    case WM_MOUSEMOVE:
        onMouseMove(p);
        return 0;
    case WM_MOUSELEAVE:
        tracking_ = false;
        hot_ = Part::None;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        Part pressed = pressed_;
        int pressedRow = pressedRow_, drop = dropRow_, row;
        ReleaseCapture();
        Part part = hitTest(p, row);
        if (drop >= 0) moveSelected(drop);
        else if (pressed == Part::Row && row == pressedRow && !(wp & (MK_CONTROL | MK_SHIFT)))
            selectOnly(row);
        else if (pressed == Part::Add && part == Part::Add) send(ListAction::Add);
        else if (pressed == Part::Detach && part == Part::Detach) send(ListAction::ToggleDetached);
        return 0;
    }
    case WM_CAPTURECHANGED:
        pressed_ = Part::None;
        dropRow_ = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
        return 0;
    case WM_MOUSEWHEEL: {
        UINT lines = 3;
        SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
        int perNotch = lines == WHEEL_PAGESCROLL ? viewHeight() : int(lines) * rowHeight();
        wheelRemainder_ += GET_WHEEL_DELTA_WPARAM(wp) * perNotch;
        scrollTo(scroll_ - wheelRemainder_ / WHEEL_DELTA);
        wheelRemainder_ %= WHEEL_DELTA;
        return 0;
    }
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

void Playlist::paint(HDC dc, const RECT& rc) {
    using namespace Gdiplus;
    theme::fill(dc, rc, theme::colors.background);
    HFONT font = theme::createFont(px(13));
    HGDIOBJ oldFont = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    auto text = [&](RECT r, const std::wstring& t, COLORREF c, UINT format) {
        SetTextColor(dc, c);
        DrawTextW(dc, t.c_str(), int(t.size()), &r,
                  format | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    };

    const int header = headerHeight(), height = rowHeight();
    const int right = rc.right - (maxScroll() > 0 ? px(kScrollbar) : 0);
    int last = std::min(count(), (scroll_ + viewHeight() + height - 1) / height);
    for (int i = scroll_ / height; i < last; ++i) {
        const Item& item = items_[i];
        RECT r{0, header + i * height - scroll_, right, 0};
        r.bottom = r.top + height;
        if (item.selected) theme::fill(dc, r, theme::colors.hover);
        if (item.current) theme::fill(dc, {0, r.top, px(3), r.bottom}, theme::colors.accent);
        RECT label{px(12), r.top, r.right - px(8), r.bottom};
        COLORREF c = item.failed    ? theme::colors.boost
                     : item.current ? theme::colors.accent
                                    : theme::colors.text;
        if (item.duration > 0) {
            std::wstring length = theme::formatTime(int(item.duration));
            SIZE size;
            GetTextExtentPoint32W(dc, length.c_str(), int(length.size()), &size);
            text(label, length, item.current ? theme::colors.accent : theme::colors.dim, DT_RIGHT);
            label.right -= size.cx + px(12);
        }
        text(label, item.failed ? str::kUnplayable + item.name : item.name, c, DT_LEFT);
    }
    if (dropRow_ >= 0) {
        int y = header + dropRow_ * height - scroll_;
        theme::fill(dc, {0, y - px(1), right, y + px(1)}, theme::colors.accent);
    }
    if (items_.empty()) {
        RECT r{px(12), header, rc.right - px(12), rc.bottom};
        text(r, str::kDropHere, theme::colors.dim, DT_CENTER);
    }

    // The header is drawn last, over a partly scrolled first row.
    theme::fill(dc, {0, 0, rc.right, header}, theme::colors.bar);
    std::wstring title = str::kPlaylist;
    if (count()) title += str::kCountStart + std::to_wstring(count()) + str::kCountEnd;
    text({px(12), 0, addButton().left, header}, title, theme::colors.text, DT_LEFT);
    SelectObject(dc, oldFont);
    DeleteObject(font);

    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const float s = GetDpiForWindow(hwnd_) / 96.0f;
    theme::iconButton(g, addButton(), s, hot_ == Part::Add, theme::colors.text, [&](Brush&, Pen& p) {
        g.DrawLine(&p, -7.0f, 0.0f, 7.0f, 0.0f);
        g.DrawLine(&p, 0.0f, -7.0f, 0.0f, 7.0f);
    });
    theme::iconButton(g, detachButton(), s, hot_ == Part::Detach, theme::colors.text,
                      [&](Brush& b, Pen& p) {
        if (detached_) {  // a window with a panel at its right: dock
            g.DrawRectangle(&p, -8.0f, -6.5f, 16.0f, 13.0f);
            g.FillRectangle(&b, 2.0f, -6.5f, 6.0f, 13.0f);
        } else {  // two windows: detach
            PointF back[] = {{-3, -3}, {-3, -7.5f}, {8, -7.5f}, {8, 3}, {3.5f, 3}};
            g.DrawLines(&p, back, 5);
            g.DrawRectangle(&p, -8.0f, -3.0f, 11.5f, 10.5f);
        }
    });
    RECT t = thumb();
    if (t.bottom > t.top) {
        SolidBrush brush(theme::color(hot_ == Part::Scrollbar ? theme::colors.dim : theme::colors.track));
        g.FillRectangle(&brush, float(t.left + px(3)), float(t.top), float(px(6)),
                        float(t.bottom - t.top));
    }
}
