# Milk Tea Player

A lightweight music and video player for Windows, written in C++17 with the Win32 API.
Playback is handled by [libmpv](https://mpv.io/).

- Plays MP4, MKV, AVI, WebM, MP3, FLAC and other common formats without extra codecs
- Playlist with drag and drop, reordering and continuous playback; it can have its own window
- Volume up to 200%, in steps of 5% with the mouse wheel
- Snapshots as PNG, JPEG or WebP, with your own folder and file name pattern
- 24 themes
- Remembers window positions and sizes, the volume and more

The interface is in Japanese on a Japanese Windows and in English on any other.

See [MANUAL.txt](MANUAL.txt) for the controls. Runs on 64-bit Windows 10 (1903 or later) and
Windows 11.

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
