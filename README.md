# Milk Tea Player

Windows向けの軽量な音楽・動画プレイヤーです。C++17とWin32 APIで書かれ、再生には
[libmpv](https://mpv.io/)を使っています。

![スクリーンショット](docs/screenshot.png)

- MP4、MKV、AVI、WebM、MP3、FLACなど主要な形式を、コーデックを追加せずに再生
- プレイリスト（別ウィンドウへの分離、ドラッグ＆ドロップでの追加、並べ替え、連続再生）
- 最大200%の音量、マウスホイールで5%ずつ変更
- スナップショット（PNG・JPEG・WebP、保存先とファイル名を指定可能）
- 24種類のテーマ
- ウィンドウの位置とサイズ、音量などを次回の起動時に復元

操作方法は [はじめに.txt](はじめに.txt) にあります。対象はWindows 10（1903以降）と11の64ビット版です。

## ビルド（Ubuntuからのクロスコンパイル）

    sudo apt-get install g++-mingw-w64-x86-64 cmake ninja-build
    cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=$PWD/mingw-w64.cmake
    cmake --build build

実行時は `libmpv-2.dll` をexeと同じフォルダーに置く。動作確認に使ったのは
https://sourceforge.net/projects/mpv-player-windows/files/libmpv/ の
`mpv-dev-x86_64-20261108-git-55d3feb45c.7z`
（SHA-256: 7c147cb7ceaba717414e782ef4398de728f679db6e86daaa8aeb175670cb7994）。
`third_party/include` は同じ配布物のヘッダー。

配布用のzipとインストーラーは `./package.sh <libmpv-2.dll> <出力先>` で作る（要 p7zip-full、nsis）。

## 開発用オプション

- `--bench` : 起動・再生開始までの時間とメモリを標準出力に書き、起動の約5秒後に終了する
- `--名前=値` : libmpvのオプションをそのまま渡す（例 `--ao=null`）

## ライセンス

GPL-3.0-or-later。同梱するlibmpvがGPL版のため。詳細は `LICENSE.txt` と `THIRD-PARTY.txt`。
