#include "mpv_api.h"

#include <windows.h>

#include <string>
#include <type_traits>

MpvApi api;

bool MpvApi::load() {
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (n == 0 || n == MAX_PATH) return false;
    std::wstring dll(path, n);
    dll.replace(dll.find_last_of(L'\\') + 1, std::wstring::npos, L"libmpv-2.dll");
    HMODULE m = LoadLibraryW(dll.c_str());
    if (!m) return false;
    auto get = [m](auto& fn, const char* name) {
        fn = reinterpret_cast<std::decay_t<decltype(fn)>>(
            reinterpret_cast<void*>(GetProcAddress(m, name)));
        return fn != nullptr;
    };
    return get(create, "mpv_create") && get(initialize, "mpv_initialize") &&
           get(terminate_destroy, "mpv_terminate_destroy") &&
           get(set_option, "mpv_set_option") &&
           get(set_option_string, "mpv_set_option_string") &&
           get(set_property_async, "mpv_set_property_async") &&
           get(observe_property, "mpv_observe_property") &&
           get(command_async, "mpv_command_async") &&
           get(wait_event, "mpv_wait_event") &&
           get(set_wakeup_callback, "mpv_set_wakeup_callback") &&
           get(get_property, "mpv_get_property") &&
           get(get_property_async, "mpv_get_property_async") && get(hook_add, "mpv_hook_add") &&
           get(hook_continue, "mpv_hook_continue");
}

void MpvApi::disableScripts(mpv_handle* mpv) const {
    for (const char* script : {"ytdl", "load-scripts", "load-stats-overlay", "load-console",
                               "load-auto-profiles", "load-select", "load-positioning",
                               "load-commands", "load-context-menu"})
        set_option_string(mpv, script, "no");
}
