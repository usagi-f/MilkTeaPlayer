#include "theme.h"

#include <dwmapi.h>

void theme::select(int preset) {
    colors = kPresets[std::clamp(preset, 0, kPresetCount - 1)];
    // Dark menus have no documented switch; these uxtheme exports have been
    // stable since Windows 10 1903. Without them menus just stay light.
    static HMODULE uxtheme = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!uxtheme || !GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreatePseudoConsole"))
        return;
    auto setMode = reinterpret_cast<int(WINAPI*)(int)>(
        reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135))));
    auto flush = reinterpret_cast<void(WINAPI*)()>(
        reinterpret_cast<void*>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136))));
    if (setMode) setMode(colors.dark ? 2 : 3);  // ForceDark, ForceLight
    if (flush) flush();
}

void theme::applyTitleBar(HWND hwnd) {
    BOOL dark = colors.dark;
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof dark);  // DWMWA_USE_IMMERSIVE_DARK_MODE
}
