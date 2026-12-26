#pragma once

#include <mpv/client.h>

// libmpv is loaded at run time, after the window is visible, so that the size
// of the DLL never delays the window.
struct MpvApi {
    decltype(&mpv_create) create;
    decltype(&mpv_initialize) initialize;
    decltype(&mpv_terminate_destroy) terminate_destroy;
    decltype(&mpv_set_option) set_option;
    decltype(&mpv_set_option_string) set_option_string;
    decltype(&mpv_set_property_async) set_property_async;
    decltype(&mpv_observe_property) observe_property;
    decltype(&mpv_command_async) command_async;
    decltype(&mpv_wait_event) wait_event;
    decltype(&mpv_set_wakeup_callback) set_wakeup_callback;
    decltype(&mpv_get_property) get_property;
    decltype(&mpv_get_property_async) get_property_async;
    decltype(&mpv_hook_add) hook_add;
    decltype(&mpv_hook_continue) hook_continue;

    bool load();
    // The built-in scripts draw menus and consoles this player doesn't use.
    void disableScripts(mpv_handle* mpv) const;
};

extern MpvApi api;
