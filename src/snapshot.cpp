#include "snapshot.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>

namespace {

constexpr size_t kMaxLength = 180;  // leaves room for the folder in a normal path

void replaceAll(std::wstring& s, const std::wstring& from, const std::wstring& to) {
    for (size_t i = 0; (i = s.find(from, i)) != std::wstring::npos; i += to.size())
        s.replace(i, from.size(), to);
}

}  // namespace

std::wstring snapshot::defaultFolder() {
    wchar_t folder[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_MYPICTURES, nullptr, SHGFP_TYPE_CURRENT, folder)))
        return {};
    return std::wstring(folder) + L"\\Milk Tea Player";
}

bool snapshot::openFolder(HWND owner, const std::wstring& folder) {
    SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
    // Never hand a file to the shell: that would run it instead of showing a folder.
    DWORD attributes = GetFileAttributesW(folder.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        return false;
    return reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"explore", folder.c_str(), nullptr,
                                                   nullptr, SW_SHOWNORMAL)) > 32;
}

std::wstring snapshot::fileName(const std::wstring& pattern, const std::wstring& name, int number,
                                const std::wstring& format) {
    std::wstring s = pattern;
    if (s.find(L"{number}") == std::wstring::npos && number > 1) s += L"_{number}";
    // The number goes in first, so that a video whose name contains "{number}" stays intact.
    replaceAll(s, L"{number}", std::to_wstring(number));
    replaceAll(s, L"{name}", name.substr(0, kMaxLength));
    for (wchar_t& c : s)
        if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) c = L'_';
    s.erase(0, s.find_first_not_of(L' '));
    if (s.empty()) s = L"snapshot_" + std::to_wstring(number);
    return s + L"." + format;
}

std::wstring snapshot::nextPath(const std::wstring& folder, const std::wstring& pattern,
                                const std::wstring& name, const std::wstring& format,
                                const std::vector<std::wstring>& taken) {
    std::wstring base = folder;
    if (!base.empty() && base.back() != L'\\') base += L'\\';
    for (int number = 1;; ++number) {
        std::wstring path = base + fileName(pattern, name, number, format);
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
            std::find(taken.begin(), taken.end(), path) == taken.end())
            return path;
    }
}
