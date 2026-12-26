#include "settings.h"

#include <shlobj.h>

#include <string>
#include <type_traits>

namespace {

std::wstring settingsFile(bool createFolder) {
    wchar_t folder[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, folder)))
        return {};
    std::wstring path = std::wstring(folder) + L"\\MilkTeaPlayer";
    if (createFolder) CreateDirectoryW(path.c_str(), nullptr);
    return path + L"\\settings.ini";
}

// Visits every value once, so that loading and saving can't drift apart.
template <typename S, typename Visit>
void visitAll(S& s, Visit visit) {
    auto window = [&](const wchar_t* section, auto& w) {
        visit(section, L"valid", w.valid);
        visit(section, L"maximized", w.maximized);
        visit(section, L"left", w.rect.left);
        visit(section, L"top", w.rect.top);
        visit(section, L"right", w.rect.right);
        visit(section, L"bottom", w.rect.bottom);
    };
    window(L"main", s.main);
    window(L"playlist", s.playlist);
    visit(L"playlist", L"visible", s.playlistVisible);
    visit(L"playlist", L"detached", s.playlistDetached);
    visit(L"playlist", L"width", s.playlistWidth);
    visit(L"fullscreen", L"bar_x", s.barX);
    visit(L"fullscreen", L"bar_y", s.barY);
    visit(L"audio", L"volume", s.volume);
    visit(L"audio", L"muted", s.muted);
    visit(L"view", L"theme", s.theme);
    visit(L"snapshot", L"folder", s.snapshotFolder);
    visit(L"snapshot", L"pattern", s.snapshotPattern);
    visit(L"snapshot", L"format", s.snapshotFormat);
}

// Windows writes the file as Unicode only if it already starts with a UTF-16 mark.
void ensureUnicode(const std::wstring& file) {
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    WORD mark = 0;
    DWORD n = 0;
    if (!ReadFile(h, &mark, sizeof mark, &n, nullptr) || n != sizeof mark || mark != 0xFEFF) {
        // Every value is about to be written again, so the old text can go.
        mark = 0xFEFF;
        SetFilePointer(h, 0, nullptr, FILE_BEGIN);
        SetEndOfFile(h);
        WriteFile(h, &mark, sizeof mark, &n, nullptr);
    }
    CloseHandle(h);
}

}  // namespace

void Settings::load() {
    std::wstring file = settingsFile(false);
    visitAll(*this, [&](const wchar_t* section, const wchar_t* key, auto& value) {
        using T = std::remove_reference_t<decltype(value)>;
        if constexpr (std::is_same_v<T, std::wstring>) {
            wchar_t text[1024];
            GetPrivateProfileStringW(section, key, value.c_str(), text, 1024, file.c_str());
            value = text;
        } else {
            value = T(int(GetPrivateProfileIntW(section, key, int(value), file.c_str())));
        }
    });
}

void Settings::save() const {
    std::wstring file = settingsFile(true);
    ensureUnicode(file);
    visitAll(*this, [&](const wchar_t* section, const wchar_t* key, const auto& value) {
        std::wstring text;
        if constexpr (std::is_same_v<decltype(value), const std::wstring&>)
            text = L"\"" + value + L"\"";  // the quotes keep spaces and are dropped on reading
        else
            text = std::to_wstring(long(value));
        WritePrivateProfileStringW(section, key, text.c_str(), file.c_str());
    });
}
