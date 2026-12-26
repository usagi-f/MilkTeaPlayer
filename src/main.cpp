// Milk Tea Player: windows and their layout, keyboard and mouse input, full screen.
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

#include "control_bar.h"
#include "duration_probe.h"
#include "player.h"
#include "playlist.h"
#include "registration.h"
#include "settings.h"
#include "settings_window.h"
#include "snapshot.h"
#include "strings.h"
#include "theme.h"
#include "toast.h"

bool bench = false;

namespace {

constexpr UINT WM_APP_MPV = WM_APP + 1;
constexpr UINT WM_APP_ACTION = WM_APP + 2;
constexpr UINT WM_APP_LIST = WM_APP + 3;
constexpr UINT WM_APP_PROBE = WM_APP + 4;
constexpr UINT WM_APP_THEME = WM_APP + 5;
constexpr ULONG_PTR kOpenFile = 1;       // WM_COPYDATA from another start of the player
constexpr ULONGLONG kOpenBurstMs = 1500;  // files opened together arrive within this time
constexpr UINT_PTR kHideTimer = 1;
constexpr UINT_PTR kBenchTimer = 2;
constexpr UINT_PTR kProbeTimer = 3;
constexpr UINT_PTR kPositionTimer = 4;
constexpr UINT kPositionIntervalMs = 100;
constexpr UINT kHideDelayMs = 2000;
constexpr UINT kProbeDelayMs = 400;  // lets playback start first
constexpr double kSeekStep = 10;
constexpr int kSplitter = 5;
constexpr int kMinPanel = 180;
constexpr int kMinVideo = 240;

Player player;
ControlBar dockedBar;    // below the video
ControlBar floatingBar;  // over the video in full screen
Playlist playlist;
DurationProbe probe;
Toast toast;
Settings settings;
HWND mainWindow = nullptr;
HWND playlistFrame = nullptr;  // holds the playlist while it is detached
HWND videoWindow = nullptr;
std::wstring fileName;
std::wstring errorText;  // shown in place of the hint until something else plays
bool fullscreen = false;
bool cursorHidden = false;
bool followingPosition = false;
WINDOWPLACEMENT restorePlacement{};
POINT lastMouse{};
int wheelRemainder = 0;
bool splitterDragging = false;
bool menuOpen = false;
bool shownMuted = false;
ULONGLONG lastOpened = 0;

enum class Command : UINT {
    None, PlayPause, Stop, Previous, Next, Back, Forward, Open, VolumeUp, VolumeDown, Mute,
    Snapshot, SnapshotFolder, Fullscreen, Playlist, Detach, Settings,
};

int px(int v) { return theme::scale(mainWindow, v); }

void showError(const std::wstring& text) {
    MessageBoxW(mainWindow, text.c_str(), L"Milk Tea Player", MB_ICONERROR);
}

void refreshBars() {
    BarState state{playlist.previous() >= 0, playlist.next() >= 0, settings.playlistVisible};
    dockedBar.setState(state);
    floatingBar.setState(state);
    // The position is followed only while it is moving and can be seen.
    bool seen = fullscreen ? IsWindowVisible(floatingBar.window()) : !IsIconic(mainWindow);
    bool follow = seen && player.hasFile() && !player.paused();
    if (follow == followingPosition) return;
    followingPosition = follow;
    if (follow) {
        player.updatePosition();
        SetTimer(mainWindow, kPositionTimer, kPositionIntervalMs, nullptr);
    } else {
        KillTimer(mainWindow, kPositionTimer);
    }
}

bool panelDocked() {
    return settings.playlistVisible && !settings.playlistDetached && !fullscreen;
}

// The strip between the video and the docked playlist.
RECT splitterRect() {
    if (!panelDocked()) return {};
    RECT rc;
    GetClientRect(mainWindow, &rc);
    int most = std::max(px(kMinPanel), int(rc.right) - px(kMinVideo));
    int width = std::clamp(px(settings.playlistWidth), px(kMinPanel), most);
    int left = std::max(0, int(rc.right) - width - px(kSplitter));
    return {left, 0, left + px(kSplitter), std::max(0L, rc.bottom - px(ControlBar::kHeight))};
}

void layoutChildren() {
    RECT rc;
    GetClientRect(mainWindow, &rc);
    int bar = fullscreen ? 0 : std::min<int>(px(ControlBar::kHeight), rc.bottom);
    ShowWindow(dockedBar.window(), fullscreen ? SW_HIDE : SW_SHOWNA);
    if (!fullscreen) MoveWindow(dockedBar.window(), 0, rc.bottom - bar, rc.right, bar, TRUE);
    int videoWidth = rc.right;
    if (panelDocked()) {
        RECT s = splitterRect();
        videoWidth = s.left;
        MoveWindow(playlist.window(), s.right, 0, rc.right - s.right, rc.bottom - bar, TRUE);
        InvalidateRect(mainWindow, &s, TRUE);
    }
    if (!settings.playlistDetached)
        ShowWindow(playlist.window(), panelDocked() ? SW_SHOWNA : SW_HIDE);
    MoveWindow(videoWindow, 0, 0, videoWidth, rc.bottom - bar, TRUE);
    toast.place();
}

WindowState captureWindow(HWND hwnd, WINDOWPLACEMENT placement) {
    WindowState state;
    placement.length = sizeof placement;
    if (hwnd != mainWindow || !fullscreen) GetWindowPlacement(hwnd, &placement);
    state.valid = true;
    state.maximized = placement.showCmd == SW_SHOWMAXIMIZED ||
                      (placement.showCmd == SW_SHOWMINIMIZED &&
                       (placement.flags & WPF_RESTORETOMAXIMIZED));
    state.rect = placement.rcNormalPosition;
    return state;
}

// Moves a hidden window to where it was, unless that monitor is gone.
void restoreWindow(HWND hwnd, const WindowState& state) {
    if (!state.valid || IsRectEmpty(&state.rect) ||
        !MonitorFromRect(&state.rect, MONITOR_DEFAULTTONULL))
        return;
    WINDOWPLACEMENT placement{};
    placement.length = sizeof placement;
    placement.showCmd = SW_HIDE;
    placement.rcNormalPosition = state.rect;
    // The first call may bring the window to a monitor with another scale, which
    // resizes it; the second one then sets the exact size.
    SetWindowPlacement(hwnd, &placement);
    SetWindowPlacement(hwnd, &placement);
}

void saveSettings() {
    if (bench) return;
    settings.main = captureWindow(mainWindow, restorePlacement);
    if (IsWindowVisible(playlistFrame))
        settings.playlist = captureWindow(playlistFrame, {});
    settings.volume = player.volume();
    settings.muted = player.muted();
    settings.save();
}

// Shows, hides, docks or detaches the playlist as the settings say.
void applyPlaylistState() {
    bool detached = settings.playlistDetached;
    playlist.setDetached(detached);
    SetParent(playlist.window(), detached ? playlistFrame : mainWindow);
    if (detached) {
        if (!settings.playlist.valid) {
            RECT r;
            GetWindowRect(mainWindow, &r);
            MONITORINFO monitor{};
            monitor.cbSize = sizeof monitor;
            GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &monitor);
            int width = px(340);
            int left = std::min<int>(r.right, monitor.rcWork.right - width);
            SetWindowPos(playlistFrame, nullptr, left, r.top, width, r.bottom - r.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            settings.playlist.valid = true;
        }
        RECT rc;
        GetClientRect(playlistFrame, &rc);
        MoveWindow(playlist.window(), 0, 0, rc.right, rc.bottom, TRUE);
        ShowWindow(playlist.window(), SW_SHOWNA);
    }
    bool showFrame = detached && settings.playlistVisible;
    bool wasShown = IsWindowVisible(playlistFrame);
    if (showFrame != wasShown) {
        bool maximize = showFrame && settings.playlist.maximized;
        ShowWindow(playlistFrame, !showFrame ? SW_HIDE : maximize ? SW_SHOWMAXIMIZED : SW_SHOWNA);
    }
    layoutChildren();
    refreshBars();
}

void togglePlaylist() {
    settings.playlistVisible = !settings.playlistVisible;
    if (!settings.playlistVisible) {
        if (settings.playlistDetached) settings.playlist = captureWindow(playlistFrame, {});
        SetFocus(mainWindow);
    } else if (fullscreen && !settings.playlistDetached) {
        refreshBars();  // the list appears when full screen ends
        return;
    }
    applyPlaylistState();
}

void toggleDetached() {
    if (settings.playlistDetached) settings.playlist = captureWindow(playlistFrame, {});
    settings.playlistDetached = !settings.playlistDetached;
    applyPlaylistState();
    SetFocus(playlist.window());
}

void setCursorHidden(bool hidden) {
    if (cursorHidden == hidden) return;
    cursorHidden = hidden;
    SetCursor(hidden ? nullptr : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
}

void showFloatingBar() {
    RECT rc;
    GetWindowRect(mainWindow, &rc);
    SIZE size = floatingBar.floatingSize();
    auto place = [](int from, int space, int part) {
        return from + MulDiv(std::max(0, space), std::clamp(part, 0, 10000), 10000);
    };
    SetWindowPos(floatingBar.window(), HWND_TOP,
                 place(rc.left, rc.right - rc.left - size.cx, settings.barX),
                 place(rc.top, rc.bottom - rc.top - size.cy, settings.barY), size.cx, size.cy,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    setCursorHidden(false);
    SetTimer(mainWindow, kHideTimer, kHideDelayMs, nullptr);
    refreshBars();
}

void rememberFloatingBar() {
    RECT screen, bar;
    GetWindowRect(mainWindow, &screen);
    GetWindowRect(floatingBar.window(), &bar);
    int spaceX = (screen.right - screen.left) - (bar.right - bar.left);
    int spaceY = (screen.bottom - screen.top) - (bar.bottom - bar.top);
    if (!fullscreen || spaceX <= 0 || spaceY <= 0) return;
    settings.barX = MulDiv(bar.left - screen.left, 10000, spaceX);
    settings.barY = MulDiv(bar.top - screen.top, 10000, spaceY);
}

void hideFloatingBar() {
    KillTimer(mainWindow, kHideTimer);
    ShowWindow(floatingBar.window(), SW_HIDE);
    refreshBars();
}

void setFullscreen(bool on) {
    if (fullscreen == on) return;
    fullscreen = on;
    LONG_PTR style = GetWindowLongPtrW(mainWindow, GWL_STYLE);
    if (on) {
        restorePlacement.length = sizeof restorePlacement;
        GetWindowPlacement(mainWindow, &restorePlacement);
        MONITORINFO monitor{};
        monitor.cbSize = sizeof monitor;
        GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT& r = monitor.rcMonitor;
        SetWindowLongPtrW(mainWindow, GWL_STYLE, style & ~LONG_PTR(WS_OVERLAPPEDWINDOW));
        SetWindowPos(mainWindow, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        layoutChildren();
        GetCursorPos(&lastMouse);
        showFloatingBar();
    } else {
        hideFloatingBar();
        setCursorHidden(false);
        SetWindowLongPtrW(mainWindow, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(mainWindow, &restorePlacement);
        SetWindowPos(mainWindow, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        layoutChildren();
    }
}

void showVolume(bool muted) { toast.showVolume(player.volume(), Player::kMaxVolume, muted); }

void playItem(int index) {
    if (index < 0) return;
    playlist.setCurrent(index);
    fileName = playlist.name(index);
    errorText.clear();
    player.open(playlist.path(index));
    SetWindowTextW(mainWindow, (fileName + L" - Milk Tea Player").c_str());
    InvalidateRect(videoWindow, nullptr, TRUE);
}

void addFiles(std::vector<std::wstring> paths, bool play) {
    int first = playlist.add(std::move(paths));
    if (first >= 0) {
        for (int i = first; i < playlist.count(); ++i) probe.add(playlist.id(i), playlist.path(i));
        SetTimer(mainWindow, kProbeTimer, kProbeDelayMs, nullptr);
    }
    if (first >= 0 && (play || !player.hasFile() || player.finished())) playItem(first);
}

void openDialog(HWND owner, bool play) {
    std::vector<wchar_t> buffer(65536);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = owner;
    ofn.lpstrFile = buffer.data();
    ofn.nMaxFile = DWORD(buffer.size());
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_ALLOWMULTISELECT;
    if (!GetOpenFileNameW(&ofn)) return;
    // One file: its path. Several: the folder, then each name, all NUL-separated.
    std::wstring first = buffer.data();
    std::vector<std::wstring> paths;
    if (first.back() != L'\\') first += L'\\';
    for (const wchar_t* p = buffer.data() + wcslen(buffer.data()) + 1; *p; p += wcslen(p) + 1)
        paths.push_back(first + p);
    if (paths.empty()) paths.push_back(buffer.data());
    addFiles(std::move(paths), play);
}

void onDrop(HDROP drop) {
    std::vector<std::wstring> paths;
    UINT count = DragQueryFileW(drop, UINT(-1), nullptr, 0);
    for (UINT i = 0; i < count; ++i) {
        std::wstring path(DragQueryFileW(drop, i, nullptr, 0), L'\0');
        DragQueryFileW(drop, i, path.data(), UINT(path.size() + 1));
        paths.push_back(std::move(path));
    }
    DragFinish(drop);
    addFiles(std::move(paths), false);
}

void playOrPause() {
    if (player.hasFile()) player.togglePause();
    else if (playlist.startIndex() >= 0) playItem(playlist.startIndex());
    else openDialog(mainWindow, true);
}

void onPlayerEvents() {
    bool hadFile = player.hasFile();
    bool failed = player.handleEvents();
    for (const Player::Snapshot& s : player.takeFinishedSnapshots()) {
        if (s.saved) toast.showSnapshot(s.thumbnail, s.path);
        else toast.showError(str::kSnapshotFailed, s.path);
    }
    if (shownMuted != player.muted()) {
        shownMuted = player.muted();
        showVolume(shownMuted);
    }
    if (hadFile != player.hasFile()) {
        if (!player.hasFile()) SetWindowTextW(mainWindow, L"Milk Tea Player");
        InvalidateRect(videoWindow, nullptr, TRUE);
    }
    // Playing can give a better value than the file's header.
    if (player.duration() > 0 && player.hasFile() && playlist.current() >= 0 && !failed)
        playlist.setDuration(playlist.id(playlist.current()), player.duration());
    bool dragging = dockedBar.dragging() || floatingBar.dragging();
    if (failed) playlist.markCurrentFailed();
    if ((failed || (player.finished() && !dragging)) && playlist.next() >= 0)
        playItem(playlist.next());
    else if (failed)
        errorText = str::kCannotPlay + fileName;
    if (failed) InvalidateRect(videoWindow, nullptr, TRUE);
    refreshBars();
}

std::wstring snapshotFolder() {
    return settings.snapshotFolder.empty() ? snapshot::defaultFolder() : settings.snapshotFolder;
}

void takeSnapshot() {
    if (!player.hasVideo()) return;
    std::wstring folder = snapshotFolder();
    SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);  // a failure shows up when saving
    int format = std::clamp(settings.snapshotFormat, 0, int(std::size(snapshot::kFormats)) - 1);
    player.saveSnapshot(snapshot::nextPath(folder, settings.snapshotPattern,
                                           fileName.substr(0, fileName.rfind(L'.')),
                                           snapshot::kFormats[format], player.pendingSnapshots()));
}

void run(Command command) {
    switch (command) {
    case Command::None: return;
    case Command::PlayPause: playOrPause(); break;
    case Command::Stop: player.stop(); break;
    case Command::Previous: playItem(playlist.previous()); break;
    case Command::Next: playItem(playlist.next()); break;
    case Command::Back: player.seekBy(-kSeekStep); break;
    case Command::Forward: player.seekBy(kSeekStep); break;
    case Command::Open: openDialog(mainWindow, true); break;
    case Command::VolumeUp: player.stepVolume(1), showVolume(false); break;
    case Command::VolumeDown: player.stepVolume(-1), showVolume(false); break;
    case Command::Mute: player.toggleMute(); break;
    case Command::Snapshot: takeSnapshot(); break;
    case Command::SnapshotFolder:
        if (!snapshot::openFolder(mainWindow, snapshotFolder()))
            toast.showError(str::kFolderFailed, snapshotFolder());
        break;
    case Command::Fullscreen: setFullscreen(!fullscreen); break;
    case Command::Playlist: togglePlaylist(); break;
    case Command::Detach: toggleDetached(); break;
    case Command::Settings:
        toast.hide();
        settings_window::open(mainWindow, settings, WM_APP_THEME);
        break;
    }
    refreshBars();
}

void showMenu(POINT at) {
    if (at.x == -1 && at.y == -1) {  // opened with the keyboard
        at = {px(24), px(24)};
        ClientToScreen(mainWindow, &at);
    }
    HMENU menu = CreatePopupMenu();
    auto add = [menu](Command command, const wchar_t* text, bool enabled = true,
                      bool checked = false) {
        AppendMenuW(menu, (enabled ? MF_ENABLED : MF_GRAYED) | (checked ? MF_CHECKED : 0),
                    UINT_PTR(command), text);
    };
    auto separator = [menu] { AppendMenuW(menu, MF_SEPARATOR, 0, nullptr); };
    const bool open = player.hasFile();
    add(Command::PlayPause, open && !player.paused() ? str::kPause : str::kPlay,
        open || playlist.count() > 0);
    add(Command::Stop, str::kStop, open);
    add(Command::Previous, str::kPrevious, playlist.previous() >= 0);
    add(Command::Next, str::kNext, playlist.next() >= 0);
    add(Command::Back, str::kBack, open);
    add(Command::Forward, str::kForward, open);
    separator();
    add(Command::VolumeUp, str::kVolumeUp, player.volume() < Player::kMaxVolume);
    add(Command::VolumeDown, str::kVolumeDown, player.volume() > 0);
    add(Command::Mute, str::kMute, true, player.muted());
    separator();
    add(Command::Snapshot, str::kSnapshot, player.hasVideo());
    add(Command::SnapshotFolder, str::kSnapshotFolder);
    add(Command::Fullscreen, str::kFullscreen, true, fullscreen);
    add(Command::Playlist, str::kShowPlaylist, true, settings.playlistVisible);
    add(Command::Detach, str::kDetachPlaylist, settings.playlistVisible,
        settings.playlistDetached);
    separator();
    add(Command::Open, str::kOpenFile);
    add(Command::Settings, str::kOpenSettings);

    menuOpen = true;
    setCursorHidden(false);
    SetForegroundWindow(mainWindow);
    auto chosen = Command(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0,
                                         mainWindow, nullptr));
    menuOpen = false;
    DestroyMenu(menu);
    run(chosen);
}

bool onKeyDown(WPARAM key, bool repeated) {
    bool ctrl = GetKeyState(VK_CONTROL) < 0;
    Command command = Command::None;
    bool repeats = false;
    switch (key) {
    case VK_LEFT: command = Command::Back, repeats = true; break;
    case VK_RIGHT: command = Command::Forward, repeats = true; break;
    case VK_UP: command = Command::VolumeUp, repeats = true; break;
    case VK_DOWN: command = Command::VolumeDown, repeats = true; break;
    case VK_SPACE: command = Command::PlayPause; break;
    case VK_ESCAPE: setFullscreen(false); return true;
    case 'O': if (ctrl) command = Command::Open; break;
    case 'L': if (ctrl) command = Command::Playlist; break;
    case 'F': if (!ctrl) command = Command::Fullscreen; break;
    case 'M': if (!ctrl) command = Command::Mute; break;
    case 'N': if (!ctrl) command = Command::Next; break;
    case 'P': if (!ctrl) command = Command::Previous; break;
    case 'S': if (!ctrl) command = Command::Snapshot; break;
    }
    if (command == Command::None) return false;
    if (repeats || !repeated) run(command);
    return true;
}

// Another start of the player hands its files over to this window.
void onCopyData(const COPYDATASTRUCT& data) {
    if (data.dwData != kOpenFile || data.cbData < sizeof(wchar_t)) return;
    std::vector<std::wstring> paths;
    std::wstring all(static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t));
    for (size_t start = 0, end; (end = all.find(L'\0', start)) != std::wstring::npos;
         start = end + 1)
        if (end > start) paths.push_back(all.substr(start, end - start));
    // Explorer starts the player once per file: play the first, queue the others.
    ULONGLONG now = GetTickCount64();
    bool first = now - lastOpened > kOpenBurstMs;
    lastOpened = now;
    addFiles(std::move(paths), first);
    if (IsIconic(mainWindow)) ShowWindow(mainWindow, SW_RESTORE);
    SetForegroundWindow(mainWindow);
}

bool handOver(const std::vector<std::wstring>& files) {
    HWND other = FindWindowW(L"MilkTeaPlayer", nullptr);
    if (!other) return false;
    std::wstring all;
    for (const std::wstring& f : files) {
        DWORD n = GetFullPathNameW(f.c_str(), 0, nullptr, nullptr);
        std::wstring full(n, L'\0');
        full.resize(GetFullPathNameW(f.c_str(), n, full.data(), nullptr));
        all += (full.empty() ? f : full) + L'\0';
    }
    DWORD process = 0;
    GetWindowThreadProcessId(other, &process);
    AllowSetForegroundWindow(process);
    COPYDATASTRUCT data{kOpenFile, DWORD(all.size() * sizeof(wchar_t)), all.data()};
    DWORD_PTR handled = 0;
    return SendMessageTimeoutW(other, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data),
                               SMTO_ABORTIFHUNG, 5000, &handled) &&
           handled;
}

void onThemeChanged() {
    for (HWND w : {mainWindow, playlistFrame}) {
        theme::applyTitleBar(w);
        RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
    InvalidateRect(floatingBar.window(), nullptr, FALSE);
    settings_window::refresh();
}

void paintVideoArea(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT rc;
    GetClientRect(hwnd, &rc);
    theme::fill(dc, rc, theme::colors.background);
    HFONT font = theme::createFont(px(16));
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, theme::colors.dim);
    InflateRect(&rc, -px(24), 0);
    // Visible only while there is no picture: nothing open, or music.
    std::wstring text = player.hasFile()     ? fileName
                        : !errorText.empty() ? errorText
                                             : str::kDropOrOpen;
    DrawTextW(dc, text.c_str(), -1, &rc,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
    EndPaint(hwnd, &ps);
}

// mpv disables its own child window, so mouse input over the picture arrives here.
LRESULT CALLBACK videoProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT:
        paintVideoArea(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN:
        SetFocus(mainWindow);
        return 0;
    case WM_LBUTTONDBLCLK:
        setFullscreen(!fullscreen);
        return 0;
    case WM_MOUSEMOVE: {
        POINT p;
        GetCursorPos(&p);
        // Windows also sends this message when the mouse has not moved.
        if (fullscreen && (p.x != lastMouse.x || p.y != lastMouse.y)) showFloatingBar();
        lastMouse = p;
        return 0;
    }
    case WM_SETCURSOR:
        if (cursorHidden) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        if (videoWindow && wp != SIZE_MINIMIZED) layoutChildren();
        if (videoWindow) refreshBars();
        return 0;
    case WM_MOVE:
        toast.place();
        return 0;
    case WM_GETMINMAXINFO:
        if (mainWindow)
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {px(610), px(280)};
        return 0;
    case WM_DPICHANGED: {
        auto* r = reinterpret_cast<RECT*>(lp);
        if (!fullscreen)
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        layoutChildren();
        return 0;
    }
    case WM_KEYDOWN:
        if (onKeyDown(wp, lp & (1 << 30))) return 0;
        break;
    case WM_MOUSEWHEEL: {
        wheelRemainder += GET_WHEEL_DELTA_WPARAM(wp);
        int steps = wheelRemainder / WHEEL_DELTA;
        wheelRemainder %= WHEEL_DELTA;
        if (steps) {
            player.stepVolume(steps);
            showVolume(false);
        }
        refreshBars();
        return 0;
    }
    case WM_TIMER:
        if (wp == kHideTimer) {
            POINT p;
            GetCursorPos(&p);
            if (menuOpen || floatingBar.dragging() || floatingBar.moving() ||
                WindowFromPoint(p) == floatingBar.window()) return 0;
            hideFloatingBar();
            setCursorHidden(GetForegroundWindow() == hwnd);
        } else if (wp == kPositionTimer) {
            player.updatePosition();
        } else if (wp == kProbeTimer) {
            KillTimer(hwnd, kProbeTimer);
            probe.start();
        } else if (wp == kBenchTimer) {
            mark("after_5s");
            DestroyWindow(hwnd);
        }
        return 0;
    case WM_APP_MPV:
        onPlayerEvents();
        return 0;
    case WM_APP_PROBE:
        probe.handleEvents([](unsigned id, double s) { playlist.setDuration(id, s); });
        return 0;
    case WM_APP_ACTION:
        switch (BarAction(wp)) {
        case BarAction::Play: run(Command::PlayPause); break;
        case BarAction::Previous: run(Command::Previous); break;
        case BarAction::Next: run(Command::Next); break;
        case BarAction::Open: run(Command::Open); break;
        case BarAction::Snapshot: run(Command::Snapshot); break;
        case BarAction::Playlist: run(Command::Playlist); break;
        case BarAction::Settings: run(Command::Settings); break;
        case BarAction::VolumeSet: showVolume(false); break;
        case BarAction::Fullscreen: run(Command::Fullscreen); break;
        case BarAction::Moved: rememberFloatingBar(); break;
        }
        return 0;
    case WM_APP_THEME:
        onThemeChanged();
        return 0;
    case WM_CONTEXTMENU:
        // Right clicks on the title bar keep their usual menu.
        if (HWND(wp) == hwnd && lp != -1) break;
        showMenu({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;
    case WM_COPYDATA:
        onCopyData(*reinterpret_cast<COPYDATASTRUCT*>(lp));
        return TRUE;
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        theme::fill(HDC(wp), rc, theme::colors.background);
        return 1;
    }
    case WM_APP_LIST:
        switch (ListAction(wp)) {
        case ListAction::Play: playItem(int(lp)); break;
        case ListAction::Add: openDialog(GetAncestor(playlist.window(), GA_ROOT), false); break;
        case ListAction::ToggleDetached: toggleDetached(); break;
        case ListAction::Changed: refreshBars(); break;
        }
        return 0;
    case WM_DROPFILES:
        onDrop(reinterpret_cast<HDROP>(wp));
        return 0;
    case WM_SETCURSOR:
        if (HWND(wp) == hwnd && LOWORD(lp) == HTCLIENT && panelDocked()) {
            SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32644)));  // IDC_SIZEWE
            return TRUE;
        }
        break;
    // Only the splitter is not covered by a child window.
    case WM_LBUTTONDOWN:
        if (panelDocked()) {
            splitterDragging = true;
            SetCapture(hwnd);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (splitterDragging) {
            RECT rc;
            GetClientRect(hwnd, &rc);
            int width = std::clamp<int>(rc.right - GET_X_LPARAM(lp) - px(kSplitter) / 2,
                                        px(kMinPanel),
                                        std::max(px(kMinPanel), int(rc.right) - px(kMinVideo)));
            settings.playlistWidth = MulDiv(width, 96, GetDpiForWindow(hwnd));
            layoutChildren();
        }
        return 0;
    case WM_LBUTTONUP:
        if (splitterDragging) ReleaseCapture();
        return 0;
    case WM_CAPTURECHANGED:
        splitterDragging = false;
        return 0;
    case WM_ENDSESSION:
        if (wp) saveSettings();
        return 0;
    case WM_CLOSE:
        saveSettings();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK frameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        if (settings.playlistDetached && wp != SIZE_MINIMIZED)
            MoveWindow(playlist.window(), 0, 0, LOWORD(lp), HIWORD(lp), TRUE);
        return 0;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {theme::scale(hwnd, 220),
                                                            theme::scale(hwnd, 160)};
        return 0;
    case WM_DPICHANGED: {
        auto* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE && settings.playlistDetached) SetFocus(playlist.window());
        return 0;
    case WM_DROPFILES:
        return SendMessageW(mainWindow, msg, wp, lp);
    case WM_CLOSE:  // only hides the list
        if (settings.playlistVisible) togglePlaylist();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void registerClass(HINSTANCE instance, const wchar_t* name, WNDPROC proc, UINT style) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = style;
    wc.lpfnWndProc = proc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wc.lpszClassName = name;
    RegisterClassExW(&wc);
}

}  // namespace

// With --bench, prints milliseconds since process creation and memory use.
void mark(const char* what) {
    if (!bench) return;
    FILETIME created, exited, kernel, user, now;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    GetSystemTimePreciseAsFileTime(&now);
    auto ticks = [](FILETIME t) { return (ULONGLONG(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    PROCESS_MEMORY_COUNTERS mem{};
    GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof mem);
    char line[160];
    int n = snprintf(line, sizeof line, "%s ms=%.0f working_set_mb=%.1f\r\n", what,
                     double(ticks(now) - ticks(created)) / 1e4, mem.WorkingSetSize / 1048576.0);
    DWORD written;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), line, n, &written, nullptr);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    str::selectLanguage();
    std::vector<std::wstring> files;
    Player::Options options;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        size_t eq = a.find(L'=');
        if (a == L"--register") return registration::add() ? 0 : 1;
        if (a == L"--unregister") return registration::remove(), 0;
        if (a == L"--bench") bench = true;
        else if (a.rfind(L"--language=", 0) == 0) str::selectLanguage(a.c_str() + eq + 1);
        else if (a.rfind(L"--", 0) == 0 && eq != std::wstring::npos)
            options.emplace_back(toUtf8(a.substr(2, eq - 2)), toUtf8(a.substr(eq + 1)));
        else files.push_back(a);
    }
    LocalFree(argv);

    // Files go to a player that is already open. The mutex makes several starts
    // at once wait until the first one has its window.
    HANDLE starting = nullptr;
    if (!files.empty() && !bench) {
        starting = CreateMutexW(nullptr, FALSE, L"Local\\MilkTeaPlayer.Starting");
        if (starting) WaitForSingleObject(starting, 5000);
        if (handOver(files)) return 0;
        lastOpened = GetTickCount64();
    }
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)))
        return 1;
    ULONG_PTR gdiplus = 0;
    Gdiplus::GdiplusStartupInput gdiplusInput;
    Gdiplus::GdiplusStartup(&gdiplus, &gdiplusInput, nullptr);

    registerClass(instance, L"MilkTeaPlayer", windowProc, 0);
    registerClass(instance, L"MilkTeaVideo", videoProc, CS_DBLCLKS);
    registerClass(instance, L"MilkTeaPlaylistFrame", frameProc, 0);
    ControlBar::registerClass(instance);
    Playlist::registerClass(instance);
    settings_window::registerClass(instance);
    Toast::registerClass(instance);
    if (!bench) settings.load();
    theme::select(settings.theme);

    mainWindow = CreateWindowExW(WS_EX_ACCEPTFILES, L"MilkTeaPlayer", L"Milk Tea Player",
                                 WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                                 CW_USEDEFAULT, 960, 640, nullptr, nullptr, instance, nullptr);
    SetWindowPos(mainWindow, nullptr, 0, 0, px(960), px(640), SWP_NOMOVE | SWP_NOZORDER);
    playlistFrame = CreateWindowExW(WS_EX_ACCEPTFILES, L"MilkTeaPlaylistFrame",
                                    str::kPlaylistWindow,
                                    WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                                    CW_USEDEFAULT, 340, 640, nullptr, nullptr, instance, nullptr);
    theme::applyTitleBar(mainWindow);
    theme::applyTitleBar(playlistFrame);
    dockedBar.create(mainWindow, &player, WM_APP_ACTION, false);
    floatingBar.create(mainWindow, &player, WM_APP_ACTION, true);
    videoWindow = CreateWindowExW(0, L"MilkTeaVideo", nullptr,
                                  WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0,
                                  0, 0, mainWindow, nullptr, instance, nullptr);
    playlist.create(mainWindow, WM_APP_LIST);
    toast.create(mainWindow, videoWindow);
    probe.init(mainWindow, WM_APP_PROBE);
    restoreWindow(mainWindow, settings.main);
    restoreWindow(playlistFrame, settings.playlist);
    applyPlaylistState();
    if (settings.main.maximized && (show == SW_SHOWNORMAL || show == SW_SHOWDEFAULT))
        show = SW_SHOWMAXIMIZED;
    ShowWindow(mainWindow, show);
    SetForegroundWindow(mainWindow);
    UpdateWindow(mainWindow);
    mark("window_shown");

    if (!player.start(mainWindow, WM_APP_MPV, videoWindow, options)) {
        showError(str::kNoEngine);
        return 1;
    }
    mark("engine_ready");
    player.setVolume(settings.volume);
    shownMuted = settings.muted;
    if (settings.muted) player.toggleMute();
    if (!files.empty()) addFiles(std::move(files), true);
    if (starting) {
        ReleaseMutex(starting);
        CloseHandle(starting);
    }
    if (bench) SetTimer(mainWindow, kBenchTimer, 5000, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (settings_window::handleMessage(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    probe.shutdown();
    player.shutdown();
    Gdiplus::GdiplusShutdown(gdiplus);
    CoUninitialize();
    return 0;
}
