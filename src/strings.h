// Every text the user can read, in English and Japanese.
#pragma once

namespace str {

// Picks Japanese on a Japanese Windows and English on any other. Call this before
// anything is shown; "en" or "ja" overrides the choice.
void selectLanguage(const wchar_t* language = nullptr);

// X(name, English, Japanese). In menu texts, the part after the tab is the
// shortcut. kCannotPlay and kUnplayable are followed by a file name.
#define MILK_TEA_TEXTS(X)                                                                         \
    X(kFont, L"Segoe UI", L"Yu Gothic UI")                                                        \
                                                                                                  \
    /* Context menu */                                                                            \
    X(kPlay, L"Play\tSpace", L"再生\tSpace")                                                      \
    X(kPause, L"Pause\tSpace", L"一時停止\tSpace")                                                \
    X(kStop, L"Stop", L"停止")                                                                    \
    X(kPrevious, L"Previous\tP", L"前へ\tP")                                                      \
    X(kNext, L"Next\tN", L"次へ\tN")                                                              \
    X(kBack, L"Back 10 seconds\tLeft", L"10秒戻る\t←")                                            \
    X(kForward, L"Forward 10 seconds\tRight", L"10秒進む\t→")                                     \
    X(kVolumeUp, L"Volume up\tUp", L"音量を上げる\t↑")                                            \
    X(kVolumeDown, L"Volume down\tDown", L"音量を下げる\t↓")                                      \
    X(kMute, L"Mute\tM", L"ミュート\tM")                                                          \
    X(kSnapshot, L"Take snapshot\tS", L"スナップショットを撮る\tS")                               \
    X(kSnapshotFolder, L"Open snapshot folder", L"スナップショットの保存先を開く")                \
    X(kFullscreen, L"Full screen\tF", L"フルスクリーン\tF")                                       \
    X(kShowPlaylist, L"Playlist\tCtrl+L", L"プレイリスト\tCtrl+L")                                \
    X(kDetachPlaylist, L"Playlist in its own window", L"プレイリストを別ウィンドウに分離")        \
    X(kOpenFile, L"Open file…\tCtrl+O", L"ファイルを開く…\tCtrl+O")                               \
    X(kOpenSettings, L"Settings…", L"設定…")                                                      \
                                                                                                  \
    /* Main window */                                                                             \
    X(kDropOrOpen, L"Drop files here, or press Ctrl+O",                                           \
      L"ファイルをドロップ、または Ctrl+O で開く")                                                \
    X(kCannotPlay, L"Could not play ", L"再生できませんでした: ")                                 \
    X(kNoEngine, L"Could not load libmpv-2.dll. Put it in the same folder as the program.",       \
      L"libmpv-2.dll を読み込めませんでした。exeと同じフォルダーに置いてください。")              \
                                                                                                  \
    /* Playlist */                                                                                \
    X(kPlaylist, L"Playlist", L"プレイリスト")                                                    \
    X(kCountStart, L" (", L"（")                                                                  \
    X(kCountEnd, L")", L"）")                                                                     \
    X(kPlaylistWindow, L"Playlist - Milk Tea Player", L"プレイリスト - Milk Tea Player")          \
    X(kPlayItem, L"Play\tEnter", L"再生\tEnter")                                                  \
    X(kRemoveItem, L"Remove from list\tDelete", L"一覧から外す\tDelete")                          \
    X(kSelectAll, L"Select all\tCtrl+A", L"すべて選択\tCtrl+A")                                   \
    X(kAddFiles, L"Add files…", L"ファイルを追加…")                                               \
    X(kDetach, L"Move to its own window", L"別ウィンドウに分離")                                  \
    X(kAttach, L"Move back to the main window", L"メインウィンドウに戻す")                        \
    X(kUnplayable, L"Can't play: ", L"再生不可: ")                                                \
    X(kDropHere, L"Drop files here", L"ここにファイルをドロップ")                                 \
                                                                                                  \
    /* Messages over the picture */                                                               \
    X(kVolume, L"Volume", L"音量")                                                                \
    X(kMuted, L"Muted", L"ミュート中")                                                            \
    X(kSnapshotSaved, L"Snapshot saved", L"スナップショットを保存しました")                       \
    X(kSnapshotFailed, L"Could not save the snapshot",                                            \
      L"スナップショットを保存できませんでした")                                                  \
    X(kFolderFailed, L"Could not open the snapshot folder",                                       \
      L"保存先のフォルダーを開けませんでした")                                                    \
                                                                                                  \
    /* Settings */                                                                                \
    X(kSettingsWindow, L"Settings - Milk Tea Player", L"設定 - Milk Tea Player")                  \
    X(kTheme, L"Theme", L"テーマ")                                                                \
    X(kSnapshots, L"Snapshots", L"スナップショット")                                              \
    X(kSaveTo, L"Save to", L"保存先")                                                             \
    X(kFormat, L"Format", L"形式")                                                                \
    X(kFileName, L"File name", L"ファイル名")                                                     \
    X(kPatternHelp, L"{name} = name of the video, {number} = goes up with each snapshot",         \
      L"{name}＝動画のファイル名、{number}＝撮るたびに増える番号")                                \
    X(kExample, L"Example: ", L"例: ")                                                            \
    X(kSampleName, L"Video", L"動画")                                                             \
    X(kDefaultApp, L"Default app", L"既定のアプリ")                                               \
    X(kSetDefaultApp, L"Set as default for videos…", L"動画の既定のアプリに設定…")                \
    X(kDefaultAppHelp, L"You choose it in Windows Settings",                                      \
      L"選択は Windows の画面で行います")                                                         \
    X(kBrowse, L"Browse…", L"参照…")                                                              \
    X(kOpenFolder, L"Open", L"開く")                                                              \
    X(kOk, L"OK", L"OK")                                                                          \
    X(kCancel, L"Cancel", L"キャンセル")                                                          \
    X(kFullPathNeeded, L"Enter the full path of a folder, starting with a drive such as C:\\.",   \
      L"保存先は C:\\ などから始まるフォルダーで指定してください。")                              \
    X(kCannotOpenFolder, L"Could not open the folder.",                                           \
      L"保存先のフォルダーを開けませんでした。")                                                  \
    X(kWindowsSettingsFailed, L"Could not open Windows Settings.",                                \
      L"Windows の設定を開けませんでした。")                                                      \
                                                                                                  \
    /* Shown by Windows */                                                                        \
    X(kVideoFile, L"Video file", L"動画ファイル")                                                 \
    X(kDescription, L"Lightweight music and video player", L"軽量な音楽・動画プレイヤー")

#define X(name, english, japanese) extern const wchar_t* name;
MILK_TEA_TEXTS(X)
#undef X

}  // namespace str
