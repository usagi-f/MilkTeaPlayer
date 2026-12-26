// Thin wrapper around libmpv: playback state in, commands out.
#pragma once

#include <windows.h>

#include <atomic>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <mpv/client.h>

#include "theme.h"

class Player {
public:
    using Options = std::vector<std::pair<std::string, std::string>>;

    struct Snapshot {
        std::wstring path;
        std::shared_ptr<Gdiplus::Bitmap> thumbnail;  // may be missing
        bool saved = false;
    };

    static constexpr int kMaxVolume = 200;
    static constexpr int kVolumeStep = 5;

    // Posts `message` to `owner` whenever handleEvents() should be called.
    bool start(HWND owner, UINT message, HWND video, const Options& options);
    void shutdown();

    // Returns true if a file failed to play.
    bool handleEvents();

    void open(const std::wstring& path);
    // Asks for the current position; handleEvents() receives it. Being told about
    // every frame instead would cost noticeable processor time.
    void updatePosition();
    void togglePause();
    void stop();
    void seekTo(double seconds, bool exact);
    void seekBy(double seconds);
    void setVolume(int percent);
    void stepVolume(int steps);
    void toggleMute();
    // Saves the picture as shown, with subtitles; the format follows the extension.
    void saveSnapshot(const std::wstring& path);
    // Snapshots that are not written yet.
    std::vector<std::wstring> pendingSnapshots() const;
    // Snapshots finished since the last call, whether they worked or not.
    std::vector<Snapshot> takeFinishedSnapshots() { return std::exchange(finished_, {}); }

    bool hasFile() const { return !idle_; }
    bool hasVideo() const { return !idle_ && hasVideo_; }
    bool paused() const { return paused_ || ended_; }
    // Reached the end by itself or by seeking, and not paused by the user.
    bool finished() const { return ended_ && !paused_; }
    bool muted() const { return muted_; }
    int volume() const { return volume_; }
    double position() const { return position_; }
    double duration() const { return duration_; }

private:
    void command(std::vector<const char*> args, uint64_t id = 0);
    void setFlag(const char* name, bool value);
    void sendVolume();
    void sendSeek(double seconds, bool exact);

    mpv_handle* mpv_ = nullptr;
    HWND owner_ = nullptr;
    UINT message_ = 0;
    std::atomic<bool> notified_{false};
    bool positionAsked_ = false;
    bool idle_ = true;
    bool paused_ = false;
    bool ended_ = false;
    bool muted_ = false;
    bool hasVideo_ = false;
    std::vector<Snapshot> snapshots_;  // replies arrive in the order of the requests
    std::vector<Snapshot> finished_;
    int volume_ = 100;
    double position_ = 0;
    double duration_ = 0;
    // While a seek is running, only the latest request is kept.
    bool seeking_ = false;
    bool seekQueued_ = false;
    bool queuedExact_ = false;
    double queuedSeek_ = 0;
};

std::string toUtf8(const std::wstring& s);
void mark(const char* what);
extern bool bench;
