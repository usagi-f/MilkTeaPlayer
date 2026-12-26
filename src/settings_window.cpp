#include "settings_window.h"

#include <shlobj.h>

#include <algorithm>
#include <cwctype>
#include <iterator>
#include <string>

#include "registration.h"
#include "snapshot.h"
#include "strings.h"
#include "theme.h"

namespace {

constexpr wchar_t kClassName[] = L"MilkTeaSettings";
constexpr int kWidth = 560, kHeight = 542;  // client area at 96 dpi
constexpr int kThemesPerRow = 8;
constexpr int kFormatCount = int(std::size(snapshot::kFormats));

enum Id : int { kFolder = 200, kBrowse, kOpenFolder, kPattern, kDefaultApp, kTheme = 300, kFormat = 400 };

struct Label {
    int x, y, width;
    const wchar_t* const& text;  // filled in once the language is known
    bool heading;
};
const Label kLabels[] = {
    {24, 18, 500, str::kTheme, true},
    {24, 206, 500, str::kSnapshots, true},
    {24, 240, 90, str::kSaveTo, false},
    {24, 280, 90, str::kFormat, false},
    {24, 320, 90, str::kFileName, false},
    {116, 350, 420, str::kPatternHelp, false},
    {24, 412, 500, str::kDefaultApp, true},
};

HWND window = nullptr;
HWND owner = nullptr;
UINT themeMessage = 0;
Settings* settings = nullptr;
int chosenTheme = 0;
int chosenFormat = 0;
HFONT font = nullptr;
HFONT headingFont = nullptr;
HBRUSH fieldBrush = nullptr;

int px(int v) { return theme::scale(window, v); }

std::wstring textOf(int id) {
    HWND control = GetDlgItem(window, id);
    std::wstring s(GetWindowTextLengthW(control), L'\0');
    GetWindowTextW(control, s.data(), int(s.size() + 1));
    size_t first = s.find_first_not_of(L" \"");
    if (first == std::wstring::npos) return {};
    return s.substr(first, s.find_last_not_of(L" \"") - first + 1);
}

RECT boxOf(int id) {
    auto at = [](int x, int y, int w, int h) { return RECT{px(x), px(y), px(x + w), px(y + h)}; };
    if (id >= kFormat) return at(116 + (id - kFormat) * 84, 274, 76, 30);
    if (id >= kTheme) {
        int i = id - kTheme;
        return at(24 + i % kThemesPerRow * 64, 48 + i / kThemesPerRow * 48, 60, 42);
    }
    switch (id) {
    case kFolder: return at(116, 234, 236, 30);
    case kBrowse: return at(360, 234, 84, 30);
    case kOpenFolder: return at(452, 234, 84, 30);
    case kPattern: return at(116, 314, 324, 30);
    case kDefaultApp: return at(24, 444, 250, 32);
    case IDOK: return at(344, 494, 92, 32);
    default: return at(444, 494, 92, 32);
    }
}

void layout() {
    if (font) DeleteObject(font);
    if (headingFont) DeleteObject(headingFont);
    font = theme::createFont(px(13));
    headingFont = theme::createFont(px(16));
    for (HWND c = GetWindow(window, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(c);
        RECT r = boxOf(id);
        // The box around a text field is drawn by the window.
        if (id == kFolder || id == kPattern) InflateRect(&r, -px(8), -px(6));
        MoveWindow(c, r.left, r.top, r.right - r.left, r.bottom - r.top, TRUE);
        SendMessageW(c, WM_SETFONT, WPARAM(font), TRUE);
    }
    InvalidateRect(window, nullptr, TRUE);
}

void applyColors() {
    if (fieldBrush) DeleteObject(fieldBrush);
    fieldBrush = CreateSolidBrush(theme::colors.bar);
    theme::applyTitleBar(window);
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

void previewTheme(int index) {
    theme::select(index);
    PostMessageW(owner, themeMessage, 0, 0);
}

std::wstring patternOrDefault() {
    std::wstring s = textOf(kPattern);
    return s.empty() ? snapshot::kDefaultPattern : s;
}

void paint(HDC dc, const RECT& rc) {
    theme::fill(dc, rc, theme::colors.background);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = SelectObject(dc, font);
    auto text = [&](int x, int y, int width, const std::wstring& s, bool heading, COLORREF c) {
        SelectObject(dc, heading ? headingFont : font);
        SetTextColor(dc, c);
        RECT r{px(x), px(y), px(x + width), px(y + 22)};
        DrawTextW(dc, s.c_str(), -1, &r,
                  DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    };
    for (const Label& l : kLabels)
        text(l.x, l.y, l.width, l.text, l.heading,
             l.heading ? theme::colors.accent : l.y == 350 ? theme::colors.dim : theme::colors.text);
    text(116, 372, 420,
         str::kExample + snapshot::fileName(patternOrDefault(), str::kSampleName, 1,
                                            snapshot::kFormats[chosenFormat]),
         false, theme::colors.dim);
    text(286, 449, 250, str::kDefaultAppHelp, false, theme::colors.dim);
    SelectObject(dc, old);
    for (int id : {kFolder, kPattern}) {
        RECT r = boxOf(id);
        bool focused = GetFocus() == GetDlgItem(window, id);
        theme::fill(dc, r, focused ? theme::colors.accent : theme::colors.track);
        InflateRect(&r, -1, -1);
        theme::fill(dc, r, theme::colors.bar);
    }
}

// A small picture of the player in the theme's colours.
void drawThemeSample(HDC dc, RECT r, const theme::Colors& c, bool chosen, bool focused) {
    theme::fill(dc, r, chosen ? theme::colors.accent : theme::colors.background);
    int border = px(chosen ? 3 : 1);
    InflateRect(&r, -border, -border);
    if (focused) {
        theme::fill(dc, r, theme::colors.text);
        InflateRect(&r, -1, -1);
    }
    theme::fill(dc, r, theme::colors.track);  // keeps samples visible on a similar background
    InflateRect(&r, -1, -1);
    theme::fill(dc, r, c.background);
    theme::fill(dc, {r.left, r.bottom - px(15), r.right, r.bottom}, c.bar);
    int y = r.bottom - px(9), left = r.left + px(7), right = r.right - px(7);
    theme::fill(dc, {left, y, right, y + px(3)}, c.track);
    theme::fill(dc, {left, y, left + (right - left) * 3 / 5, y + px(3)}, c.accent);
    theme::fill(dc, {left, r.top + px(7), left + px(18), r.top + px(10)}, c.text);
}

void drawButton(const DRAWITEMSTRUCT& d) {
    const int id = int(d.CtlID);
    const bool focused = (d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT);
    if (id >= kTheme && id < kFormat) {
        drawThemeSample(d.hDC, d.rcItem, theme::kPresets[id - kTheme], id - kTheme == chosenTheme,
                        focused);
        return;
    }
    const theme::Colors& c = theme::colors;
    const bool chosen = id >= kFormat && id - kFormat == chosenFormat;
    RECT r = d.rcItem;
    theme::fill(d.hDC, r, chosen || id == IDOK || focused ? c.accent : c.track);
    int border = chosen ? px(2) : 1;
    InflateRect(&r, -border, -border);
    theme::fill(d.hDC, r, d.itemState & ODS_SELECTED ? c.hover : c.bar);
    if (focused) {
        RECT focus = r;
        InflateRect(&focus, -px(2), -px(2));
        SetTextColor(d.hDC, c.text);
        SetBkColor(d.hDC, c.bar);
        DrawFocusRect(d.hDC, &focus);
    }
    wchar_t label[64];
    GetWindowTextW(d.hwndItem, label, 64);
    HGDIOBJ old = SelectObject(d.hDC, font);
    SetBkMode(d.hDC, TRANSPARENT);
    SetTextColor(d.hDC, c.text);
    DrawTextW(d.hDC, label, -1, &r, DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(d.hDC, old);
}

void browse() {
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog))))
        return;
    dialog->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    IShellItem* item = nullptr;
    if (SUCCEEDED(SHCreateItemFromParsingName(textOf(kFolder).c_str(), nullptr, IID_IShellItem,
                                              reinterpret_cast<void**>(&item)))) {
        dialog->SetFolder(item);
        item->Release();
    }
    if (SUCCEEDED(dialog->Show(window)) && SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            SetDlgItemTextW(window, kFolder, path);
            CoTaskMemFree(path);
        }
        item->Release();
    }
    dialog->Release();
}

void showError(const wchar_t* text) {
    MessageBoxW(window, text, L"Milk Tea Player", MB_ICONEXCLAMATION);
}

// Reads the folder field; an empty one means the default. Complains about
// anything that is not a full path.
bool readFolder(std::wstring& folder) {
    folder = textOf(kFolder);
    if (folder.empty()) folder = snapshot::defaultFolder();
    bool absolute = folder.size() >= 3 && ((iswalpha(folder[0]) && folder[1] == L':' &&
                                            folder[2] == L'\\') ||
                                           folder.compare(0, 2, L"\\\\") == 0);
    if (!absolute) {
        showError(str::kFullPathNeeded);
        SetFocus(GetDlgItem(window, kFolder));
    }
    return absolute;
}

void openFolder() {
    std::wstring folder;
    if (readFolder(folder) && !snapshot::openFolder(window, folder))
        showError(str::kCannotOpenFolder);
}

void accept() {
    std::wstring folder;
    if (!readFolder(folder)) return;
    // An empty value means the default, which then follows the pictures folder.
    settings->snapshotFolder = folder == snapshot::defaultFolder() ? L"" : folder;
    settings->snapshotPattern = patternOrDefault();
    settings->snapshotFormat = chosenFormat;
    settings->theme = chosenTheme;
    settings->save();
    DestroyWindow(window);
}

void onCommand(int id, int code) {
    if (id == kFolder || id == kPattern) {
        if (code == EN_CHANGE || code == EN_SETFOCUS || code == EN_KILLFOCUS)
            InvalidateRect(window, nullptr, FALSE);
        return;
    }
    if (code != BN_CLICKED && code != BN_DOUBLECLICKED) return;
    if (id >= kFormat && id < kFormat + kFormatCount) {
        chosenFormat = id - kFormat;
        RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    } else if (id >= kTheme && id < kTheme + theme::kPresetCount) {
        chosenTheme = id - kTheme;
        previewTheme(chosenTheme);
    } else if (id == kBrowse) {
        browse();
    } else if (id == kOpenFolder) {
        openFolder();
    } else if (id == kDefaultApp) {
        if (!registration::chooseDefaultApp(window))
            showError(str::kWindowsSettingsFailed);
    } else if (id == IDOK) {
        accept();
    } else if (id == IDCANCEL) {
        if (chosenTheme != settings->theme) previewTheme(settings->theme);
        DestroyWindow(window);
    }
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT:
        theme::paintBuffered(hwnd, [](HDC dc, const RECT& rc, const RECT&) { paint(dc, rc); });
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLOREDIT:
        SetTextColor(HDC(wp), theme::colors.text);
        SetBkColor(HDC(wp), theme::colors.bar);
        return LRESULT(fieldBrush);
    case WM_DRAWITEM:
        drawButton(*reinterpret_cast<DRAWITEMSTRUCT*>(lp));
        return TRUE;
    case WM_COMMAND:
        onCommand(LOWORD(wp), HIWORD(wp));
        return 0;
    case WM_DPICHANGED: {
        auto* r = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        layout();
        return 0;
    }
    case DM_GETDEFID:
        return MAKELRESULT(IDOK, DC_HASDEFID);
    case WM_CLOSE:
        onCommand(IDCANCEL, BN_CLICKED);
        return 0;
    case WM_DESTROY:
        window = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void addControl(const wchar_t* type, const wchar_t* text, int id, DWORD style) {
    CreateWindowExW(0, type, text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, 0, 0, 0, 0, window,
                    reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
}

}  // namespace

void settings_window::registerClass(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);
}

void settings_window::open(HWND parent, Settings& current, UINT message) {
    if (window) {
        SetForegroundWindow(window);
        return;
    }
    owner = parent;
    settings = &current;
    themeMessage = message;
    chosenTheme = std::clamp(current.theme, 0, theme::kPresetCount - 1);
    chosenFormat = std::clamp(current.snapshotFormat, 0, kFormatCount - 1);

    constexpr DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    UINT dpi = GetDpiForWindow(parent);
    RECT r{0, 0, MulDiv(kWidth, dpi, 96), MulDiv(kHeight, dpi, 96)};
    AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi);
    RECT p;
    GetWindowRect(parent, &p);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    GetMonitorInfoW(MonitorFromWindow(parent, MONITOR_DEFAULTTONEAREST), &monitor);
    int width = r.right - r.left, height = r.bottom - r.top;
    const RECT& work = monitor.rcWork;
    int x = std::clamp<int>((p.left + p.right - width) / 2, work.left,
                            std::max<int>(work.left, work.right - width));
    int y = std::clamp<int>((p.top + p.bottom - height) / 2, work.top,
                            std::max<int>(work.top, work.bottom - height));
    window = CreateWindowExW(0, kClassName, str::kSettingsWindow, style, x, y, width, height,
                             parent, nullptr, GetModuleHandleW(nullptr), nullptr);
    for (int i = 0; i < theme::kPresetCount; ++i) {
        std::wstring name = std::wstring(str::kTheme) + L" " + std::to_wstring(i + 1);
        addControl(L"BUTTON", name.c_str(), kTheme + i, BS_OWNERDRAW);  // for screen readers
    }
    std::wstring folder =
        current.snapshotFolder.empty() ? snapshot::defaultFolder() : current.snapshotFolder;
    addControl(L"EDIT", folder.c_str(), kFolder, ES_AUTOHSCROLL);
    addControl(L"BUTTON", str::kBrowse, kBrowse, BS_OWNERDRAW);
    addControl(L"BUTTON", str::kOpenFolder, kOpenFolder, BS_OWNERDRAW);
    const wchar_t* formatNames[] = {L"PNG", L"JPEG", L"WebP"};
    for (int i = 0; i < kFormatCount; ++i)
        addControl(L"BUTTON", formatNames[i], kFormat + i, BS_OWNERDRAW);
    addControl(L"EDIT", current.snapshotPattern.c_str(), kPattern, ES_AUTOHSCROLL);
    addControl(L"BUTTON", str::kSetDefaultApp, kDefaultApp, BS_OWNERDRAW);
    addControl(L"BUTTON", str::kOk, IDOK, BS_OWNERDRAW);
    addControl(L"BUTTON", str::kCancel, IDCANCEL, BS_OWNERDRAW);
    layout();
    applyColors();
    ShowWindow(window, SW_SHOW);
    SetFocus(GetDlgItem(window, kTheme + chosenTheme));
}

bool settings_window::handleMessage(MSG& msg) { return window && IsDialogMessageW(window, &msg); }

void settings_window::refresh() {
    if (window) applyColors();
}
