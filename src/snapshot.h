// Where snapshots go and what they are called.
#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace snapshot {
constexpr const wchar_t* kFormats[] = {L"png", L"jpg", L"webp"};
constexpr wchar_t kDefaultPattern[] = L"{name}_{number}";

// The Milk Tea Player folder in the user's pictures.
std::wstring defaultFolder();

// Shows the folder in Explorer, creating it if no snapshot was saved there yet.
bool openFolder(HWND owner, const std::wstring& folder);

// Fills in {name} and {number} and replaces characters file names can't have.
// Without {number}, repeats get "_2", "_3" and so on.
std::wstring fileName(const std::wstring& pattern, const std::wstring& name, int number,
                      const std::wstring& format);

// The first path that neither exists nor is in `taken`.
std::wstring nextPath(const std::wstring& folder, const std::wstring& pattern,
                      const std::wstring& name, const std::wstring& format,
                      const std::vector<std::wstring>& taken);
}  // namespace snapshot
