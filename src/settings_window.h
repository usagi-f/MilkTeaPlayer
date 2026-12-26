// The settings window: theme, snapshots and default app.
#pragma once

#include <windows.h>

#include "settings.h"

namespace settings_window {
void registerClass(HINSTANCE instance);
// Opens the window or brings it to the front. `themeMessage` is posted to
// `owner` when the theme was switched, also for the preview while choosing.
void open(HWND owner, Settings& settings, UINT themeMessage);
// Handles Tab, Enter and Esc; call it for every message.
bool handleMessage(MSG& msg);
void refresh();
}  // namespace settings_window
