// Short notices over the top left corner of the video: volume, saved snapshots.
// A window of its own, so it looks the same with music, video and full screen.
#pragma once

#include <windows.h>

#include <memory>
#include <string>

#include "theme.h"

class Toast {
public:
    static void registerClass(HINSTANCE instance);
    // Appears over `area`, a child window of `owner`.
    bool create(HWND owner, HWND area);
    void showVolume(int percent, int maximum, bool muted);
    void showSnapshot(std::shared_ptr<Gdiplus::Bitmap> thumbnail, const std::wstring& path);
    void showError(const std::wstring& title, const std::wstring& detail);
    void hide() { ShowWindow(hwnd_, SW_HIDE); }
    // Follows the video area after it has moved.
    void place();

private:
    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
    // Draws in 96 dpi units on a panel of the given size, then shows it.
    template <typename Draw>
    void show(float width, float height, UINT milliseconds, Draw draw);
    void showText(const std::wstring& title, const std::wstring& detail, COLORREF titleColor,
                  std::shared_ptr<Gdiplus::Bitmap> picture);
    float availableWidth() const;

    HWND hwnd_ = nullptr;
    HWND area_ = nullptr;
};
