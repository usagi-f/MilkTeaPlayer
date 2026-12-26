// Entries under HKEY_CURRENT_USER that let Windows offer the player for media files.
#pragma once

#include <windows.h>

namespace registration {
bool add();
void remove();
// Registers and opens the Windows page where the default app is chosen. Only
// the user can make that choice; Windows doesn't let programs do it.
bool chooseDefaultApp(HWND owner);
}  // namespace registration
