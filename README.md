# Milk Tea Player

A lightweight music and video player for Windows, written in C++17 with the Win32 API.
Playback is handled by [libmpv](https://mpv.io/).

![The player with a video and the playlist](docs/main.jpg)

## Download

Get the installer (`setup.exe`) or the zip from
[Releases](https://github.com/usagi-f/MilkTeaPlayer/releases/latest). It runs on 64-bit
Windows 10 (1903 or later) and Windows 11, and no codecs or other software are needed.

The files are not signed, so Windows may show a warning the first time. Choose "More info",
then "Run anyway".

## Features

- Plays MP4, MKV, AVI, WebM, MP3, FLAC and other common formats without extra codecs
- Playlist with drag and drop, reordering and continuous playback; it can have its own window
- Volume up to 200%, in steps of 5% with the mouse wheel
- Snapshots as PNG, JPEG or WebP, with your own folder and file name pattern
- 24 themes
- Remembers window positions and sizes, the volume and more

<table>
  <tr>
    <td width="340"><a href="docs/snapshot.jpg"><img src="docs/snapshot.jpg" width="320" alt="Snapshots"></a></td>
    <td><b>Snapshots</b><br>Press S to save the current picture. A preview and the path of the file appear for a moment.</td>
  </tr>
  <tr>
    <td width="340"><a href="docs/settings.jpg"><img src="docs/settings.jpg" width="320" alt="Settings"></a></td>
    <td><b>Settings</b><br>Pick a theme and see it at once. Choose the folder, format and file name for snapshots.</td>
  </tr>
  <tr>
    <td width="340"><a href="docs/light-theme.jpg"><img src="docs/light-theme.jpg" width="320" alt="Themes"></a></td>
    <td><b>Themes</b><br>24 of them, dark and light.</td>
  </tr>
  <tr>
    <td width="340"><a href="docs/separate-playlist.png"><img src="docs/separate-playlist.png" width="320" alt="Separate playlist"></a></td>
    <td><b>Separate playlist</b><br>Give the playlist its own window and place it where you like.</td>
  </tr>
  <tr>
    <td width="340"><a href="docs/full-screen.jpg"><img src="docs/full-screen.jpg" width="320" alt="Full screen"></a></td>
    <td><b>Full screen</b><br>The control bar floats over the picture. Drag it anywhere; it stays there next time.</td>
  </tr>
</table>

The interface is in Japanese on a Japanese Windows and in English on any other.

See [MANUAL.txt](MANUAL.txt) for the controls.

## Benchmark

|  | Milk Tea Player 1.4.0 | VLC 3.0.21 |
|---|---:|---:|
| Until the window appears | 0.04 s | 0.13 s |
| Until the picture appears | 0.42 s | 0.49 s |
| Memory while playing | 89 MB | 92 MB |
| CPU while playing | 0.33% | 0.15% |
| Size on disk | 117 MB | 181 MB |

Measured on 2026-12-26 on one PC: Windows 11 (build 26300), AMD Ryzen 7 7800X3D, 64 GB RAM,
NVIDIA GeForce RTX 3070 Ti, 3840 x 2160. Other PCs will give other numbers.

- The clip is a 1080p, 30 fps H.264 video. Both players ran with their usual settings.
- The times count from the start of the program with the clip, and are the median of 7 starts
  after one warm-up.
- Memory is the private working set, as in Task Manager. CPU is the share of all 16 logical
  processors. Both cover 20 seconds of playback in a window of the same size.

The tool is in [benchmark/benchmark.cpp](benchmark/benchmark.cpp);
`cmake --build build --target benchmark` builds it.

## Building (cross-compiling on Ubuntu)

    sudo apt-get install g++-mingw-w64-x86-64 cmake ninja-build
    cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$PWD/mingw-w64.cmake
    cmake --build build

The program needs `libmpv-2.dll` in the same folder as the exe. It was tested with
`mpv-dev-x86_64-20261108-git-55d3feb45c.7z` from
https://sourceforge.net/projects/mpv-player-windows/files/libmpv/
(SHA-256: 7c147cb7ceaba717414e782ef4398de728f679db6e86daaa8aeb175670cb7994).
The headers in `third_party/include` come from the same package.

`./package.sh <libmpv-2.dll> <output folder>` makes the zip and the installer. It also needs
`p7zip-full` and `nsis`.

## Development options

- `--bench`: writes the startup time, the time until playback starts and the memory use to
  standard output, and exits about 5 seconds after launch
- `--language=en` or `--language=ja`: overrides the language of the interface
- `--name=value`: any other option is passed to libmpv as it is, for example `--ao=null`

## License

GPL-3.0-or-later, because the included libmpv is a GPL build. See `LICENSE.txt` and
`THIRD-PARTY.txt`.
