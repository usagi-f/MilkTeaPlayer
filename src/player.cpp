#include "player.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "mpv_api.h"

namespace {

constexpr uint64_t kSeekId = 1;
constexpr uint64_t kSnapshotId = 2;
constexpr uint64_t kThumbnailId = 3;
constexpr uint64_t kPositionId = 4;

enum Property : uint64_t { kDuration = 1, kPause, kEof, kIdle, kMute, kVideo };

// Scales down the picture that "screenshot-raw" returns.
std::shared_ptr<Gdiplus::Bitmap> makeThumbnail(const mpv_node& result) {
    if (result.format != MPV_FORMAT_NODE_MAP) return nullptr;
    int64_t width = 0, height = 0, stride = 0;
    const mpv_byte_array* data = nullptr;
    for (int i = 0; i < result.u.list->num; ++i) {
        const std::string key = result.u.list->keys[i];
        const mpv_node& value = result.u.list->values[i];
        if (value.format == MPV_FORMAT_INT64) {
            if (key == "w") width = value.u.int64;
            if (key == "h") height = value.u.int64;
            if (key == "stride") stride = value.u.int64;
        } else if (key == "data" && value.format == MPV_FORMAT_BYTE_ARRAY) {
            data = value.u.ba;
        }
    }
    if (!data || width <= 0 || height <= 0 || stride < width * 4 ||
        uint64_t(stride * height) > data->size)
        return nullptr;
    Gdiplus::Bitmap full(int(width), int(height), int(stride), PixelFormat32bppRGB,
                         static_cast<BYTE*>(data->data));
    // Twice the size it is shown at, for screens with a higher scale.
    double scale = std::min(1.0, std::min(288.0 / width, 216.0 / height));
    int w = std::max(1, int(width * scale)), h = std::max(1, int(height * scale));
    auto small = std::make_shared<Gdiplus::Bitmap>(w, h, PixelFormat32bppRGB);
    Gdiplus::Graphics g(small.get());
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.DrawImage(&full, Gdiplus::Rect(0, 0, w, h), 0, 0, int(width), int(height),
                Gdiplus::UnitPixel);
    return small;
}

}  // namespace

std::string toUtf8(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

bool Player::start(HWND owner, UINT message, HWND video, const Options& options) {
    owner_ = owner;
    message_ = message;
    if (!api.load() || !(mpv_ = api.create())) return false;
    int64_t wid = int64_t(reinterpret_cast<intptr_t>(video));
    api.set_option(mpv_, "wid", MPV_FORMAT_INT64, &wid);
    const std::pair<const char*, const char*> defaults[] = {
        {"config", "no"},          {"hwdec", "auto-safe"},
        // One thread is enough to feed the graphics card and saves about 20 MB. Decoding
        // without its help is not affected and still uses all it needs.
        {"hwdec-threads", "1"},
        {"osc", "no"},             {"input-default-bindings", "no"},
        {"input-vo-keyboard", "no"}, {"idle", "yes"},
        {"keep-open", "yes"},      {"keep-open-pause", "no"},
        {"drag-and-drop", "no"},   {"volume-max", "130"},
        {"osd-level", "0"},
        {"screenshot-jpeg-quality", "92"}, {"screenshot-webp-quality", "90"},
    };
    api.disableScripts(mpv_);
    for (auto& [name, value] : defaults) api.set_option_string(mpv_, name, value);
    for (auto& [name, value] : options) api.set_option_string(mpv_, name.c_str(), value.c_str());
    api.set_wakeup_callback(
        mpv_,
        [](void* self) {
            auto* p = static_cast<Player*>(self);
            // One message covers everything that happens until it is handled.
            if (!p->notified_.exchange(true)) PostMessageW(p->owner_, p->message_, 0, 0);
        },
        this);
    if (api.initialize(mpv_) < 0) return false;
    api.observe_property(mpv_, kDuration, "duration", MPV_FORMAT_DOUBLE);
    api.observe_property(mpv_, kPause, "pause", MPV_FORMAT_FLAG);
    api.observe_property(mpv_, kEof, "eof-reached", MPV_FORMAT_FLAG);
    api.observe_property(mpv_, kIdle, "idle-active", MPV_FORMAT_FLAG);
    api.observe_property(mpv_, kMute, "mute", MPV_FORMAT_FLAG);
    api.observe_property(mpv_, kVideo, "vo-configured", MPV_FORMAT_FLAG);
    sendVolume();
    return true;
}

void Player::shutdown() {
    if (mpv_) api.terminate_destroy(mpv_);
    mpv_ = nullptr;
    snapshots_.clear();
    finished_.clear();
}

bool Player::handleEvents() {
    bool failed = false;
    notified_ = false;
    while (mpv_) {
        mpv_event* e = api.wait_event(mpv_, 0);
        if (e->event_id == MPV_EVENT_NONE) break;
        if (e->event_id == MPV_EVENT_PROPERTY_CHANGE) {
            auto* p = static_cast<mpv_event_property*>(e->data);
            // A property without a value (nothing loaded) arrives as FORMAT_NONE.
            double number = p->format == MPV_FORMAT_DOUBLE ? *static_cast<double*>(p->data) : 0;
            bool flag = p->format == MPV_FORMAT_FLAG && *static_cast<int*>(p->data);
            switch (e->reply_userdata) {
            case kDuration: duration_ = number; break;
            case kPause: paused_ = flag, updatePosition(); break;
            case kEof: ended_ = flag, updatePosition(); break;
            case kIdle: idle_ = flag; break;
            case kMute: muted_ = flag; break;
            case kVideo: hasVideo_ = flag; break;
            }
        } else if (e->event_id == MPV_EVENT_COMMAND_REPLY && e->reply_userdata == kSeekId) {
            seeking_ = false;
            updatePosition();
            if (seekQueued_) {
                seekQueued_ = false;
                sendSeek(queuedSeek_, queuedExact_);
            }
        } else if (e->event_id == MPV_EVENT_COMMAND_REPLY && e->reply_userdata == kSnapshotId &&
                   !snapshots_.empty()) {
            snapshots_.front().saved = e->error >= 0;
            finished_.push_back(std::move(snapshots_.front()));
            snapshots_.erase(snapshots_.begin());
        } else if (e->event_id == MPV_EVENT_COMMAND_REPLY && e->reply_userdata == kThumbnailId) {
            // Requested just before its file, so it belongs to the first one without.
            for (Snapshot& snapshot : snapshots_) {
                if (snapshot.thumbnail) continue;
                if (e->error >= 0)
                    snapshot.thumbnail =
                        makeThumbnail(static_cast<mpv_event_command*>(e->data)->result);
                break;
            }
        } else if (e->event_id == MPV_EVENT_GET_PROPERTY_REPLY && e->reply_userdata == kPositionId) {
            positionAsked_ = false;
            auto* p = static_cast<mpv_event_property*>(e->data);
            position_ = e->error >= 0 && p->format == MPV_FORMAT_DOUBLE
                            ? *static_cast<double*>(p->data) : 0;
        } else if (e->event_id == MPV_EVENT_PLAYBACK_RESTART) {
            updatePosition();
            mark("playing");
        } else if (e->event_id == MPV_EVENT_END_FILE) {
            auto* end = static_cast<mpv_event_end_file*>(e->data);
            failed |= end->reason == MPV_END_FILE_REASON_ERROR;
        }
    }
    return failed;
}

void Player::command(std::vector<const char*> args, uint64_t id) {
    if (!mpv_) return;
    args.push_back(nullptr);
    api.command_async(mpv_, id, args.data());
}

void Player::setFlag(const char* name, bool value) {
    int v = value;
    if (mpv_) api.set_property_async(mpv_, 0, name, MPV_FORMAT_FLAG, &v);
}

void Player::open(const std::wstring& path) {
    ended_ = false;
    position_ = duration_ = 0;  // belonged to the previous file
    command({"loadfile", toUtf8(path).c_str()});
    setFlag("pause", false);
}

void Player::updatePosition() {
    if (!mpv_ || positionAsked_) return;
    positionAsked_ =
        api.get_property_async(mpv_, kPositionId, "time-pos", MPV_FORMAT_DOUBLE) >= 0;
}

void Player::togglePause() {
    if (idle_) return;
    if (ended_) {
        seekTo(0, true);
        setFlag("pause", false);
    } else {
        command({"cycle", "pause"});
    }
}

void Player::stop() { command({"stop"}); }

void Player::seekTo(double seconds, bool exact) {
    if (idle_) return;
    if (seeking_) {
        seekQueued_ = true;
        queuedSeek_ = seconds;
        queuedExact_ = exact;
    } else {
        sendSeek(seconds, exact);
    }
}

void Player::sendSeek(double seconds, bool exact) {
    char target[32];
    snprintf(target, sizeof target, "%.3f", seconds);
    seeking_ = mpv_ != nullptr;
    command({"seek", target, exact ? "absolute+exact" : "absolute+keyframes"}, kSeekId);
}

void Player::seekBy(double seconds) {
    if (idle_) return;
    char amount[32];
    snprintf(amount, sizeof amount, "%.3f", seconds);
    command({"seek", amount, "relative"});
}

void Player::setVolume(int percent) {
    volume_ = std::clamp(percent, 0, kMaxVolume);
    if (muted_) setFlag("mute", false);
    sendVolume();
}

void Player::stepVolume(int steps) {
    // Lands on multiples of 5 even if the slider left the volume in between.
    int base = steps > 0 ? volume_ / kVolumeStep
                         : (volume_ + kVolumeStep - 1) / kVolumeStep;
    setVolume((base + steps) * kVolumeStep);
}

void Player::sendVolume() {
    // mpv's scale is cubic, so its 200 would be 8 times the amplitude. Above
    // 100% this makes the percentage the actual gain: 200% is twice as loud a signal.
    double v = volume_ <= 100 ? volume_ : 100 * std::cbrt(volume_ / 100.0);
    if (mpv_) api.set_property_async(mpv_, 0, "volume", MPV_FORMAT_DOUBLE, &v);
}

void Player::toggleMute() { setFlag("mute", !muted_); }

std::vector<std::wstring> Player::pendingSnapshots() const {
    std::vector<std::wstring> paths;
    for (const Snapshot& s : snapshots_) paths.push_back(s.path);
    return paths;
}

void Player::saveSnapshot(const std::wstring& path) {
    if (!hasVideo()) return;
    snapshots_.push_back({path, nullptr, false});
    command({"screenshot-raw", "subtitles"}, kThumbnailId);
    command({"screenshot-to-file", toUtf8(path).c_str(), "subtitles"}, kSnapshotId);
}
