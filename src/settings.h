// What is carried over to the next start, kept in %APPDATA%\MilkTeaPlayer\settings.ini.
#pragma once

#include <windows.h>

#include <string>

#include "snapshot.h"

struct WindowState {
    bool valid = false;
    bool maximized = false;
    RECT rect{};
};

struct Settings {
    WindowState main, playlist;
    bool playlistVisible = false;
    bool playlistDetached = false;
    int playlistWidth = 280;  // at 96 dpi
    // Where the full screen bar is, in 1/10000 of the space it can move in.
    int barX = 5000;
    int barY = 9500;
    int volume = 100;
    bool muted = false;
    int theme = 0;                // index into theme::kPresets
    std::wstring snapshotFolder;  // empty: snapshot::defaultFolder()
    std::wstring snapshotPattern = snapshot::kDefaultPattern;
    int snapshotFormat = 0;  // index into snapshot::kFormats

    void load();
    void save() const;
};
