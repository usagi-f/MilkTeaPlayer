#!/bin/sh
# Builds the zip and the installer: ./package.sh <libmpv-2.dll> <output folder>
# Needs: cmake ninja-build g++-mingw-w64-x86-64 p7zip-full nsis
set -eu
dll=$(realpath "$1"); mkdir -p "$2"; out=$(realpath "$2")
cd "$(dirname "$0")"
version=1.4.0
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/mingw-w64.cmake" >/dev/null
cmake --build build
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
dist="$work/MilkTeaPlayer"; mkdir "$dist"
cp build/MilkTeaPlayer.exe "$dll" "$dist/"
for f in LICENSE.txt THIRD-PARTY.txt MANUAL.txt MANUAL.ja.txt; do sed 's/$/\r/' "$f" > "$dist/$f"; done
rm -f "$out/MilkTeaPlayer-$version.zip"
(cd "$work" && 7z a -mx=7 -tzip -mcu=on "$out/MilkTeaPlayer-$version.zip" MilkTeaPlayer >/dev/null) &
LC_ALL=C.UTF-8 makensis -V2 -INPUTCHARSET UTF8 -DDIST="$dist" \
    -DOUT="$out/MilkTeaPlayer-$version-setup.exe" installer/installer.nsi
wait
