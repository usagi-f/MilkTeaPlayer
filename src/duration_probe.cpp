#include "duration_probe.h"

#include "mpv_api.h"
#include "player.h"

void DurationProbe::init(HWND owner, UINT message) {
    owner_ = owner;
    message_ = message;
}

void DurationProbe::start() {
    if (mpv_ || queue_.empty() || !api.create || !(mpv_ = api.create())) return;
    api.disableScripts(mpv_);
    for (const char* off : {"config", "vid", "aid", "sid", "cache", "sub-auto", "audio-file-auto",
                            "cover-art-auto", "osc", "input-default-bindings"})
        api.set_option_string(mpv_, off, "no");
    api.set_option_string(mpv_, "vo", "null");
    api.set_option_string(mpv_, "ao", "null");
    api.set_option_string(mpv_, "idle", "yes");
    api.set_wakeup_callback(
        mpv_,
        [](void* self) {
            auto* p = static_cast<DurationProbe*>(self);
            PostMessageW(p->owner_, p->message_, 0, 0);
        },
        this);
    // Runs once a file is open, before anything is decoded; mpv waits meanwhile.
    api.hook_add(mpv_, 0, "on_preloaded", 0);
    if (api.initialize(mpv_) < 0) {
        shutdown();
        return;
    }
    loadNext();
}

void DurationProbe::shutdown() {
    queue_.clear();
    if (mpv_) api.terminate_destroy(mpv_);
    mpv_ = nullptr;
}

void DurationProbe::loadNext() {
    if (queue_.empty()) {
        shutdown();
        return;
    }
    Entry entry = std::move(queue_.front());
    queue_.pop_front();
    currentId_ = entry.id;
    std::string path = toUtf8(entry.path);
    const char* command[] = {"loadfile", path.c_str(), nullptr};
    api.command_async(mpv_, 0, command);
}

bool DurationProbe::nextResult(unsigned& id, double& seconds) {
    while (mpv_) {
        mpv_event* e = api.wait_event(mpv_, 0);
        if (e->event_id == MPV_EVENT_NONE) return false;
        if (e->event_id == MPV_EVENT_HOOK) {
            bool known = api.get_property(mpv_, "duration", MPV_FORMAT_DOUBLE, &seconds) >= 0;
            id = currentId_;
            api.hook_continue(mpv_, static_cast<mpv_event_hook*>(e->data)->id);
            // Every file ends with exactly one END_FILE, which starts the next one.
            const char* command[] = {"stop", nullptr};
            api.command_async(mpv_, 0, command);
            if (known) return true;
        } else if (e->event_id == MPV_EVENT_END_FILE) {
            loadNext();
        }
    }
    return false;
}
