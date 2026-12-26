// Reads the length of files in the background, without playing them.
#pragma once

#include <windows.h>

#include <deque>
#include <string>

#include <mpv/client.h>

class DurationProbe {
public:
    // Posts `message` to `owner` whenever handleEvents() should be called.
    void init(HWND owner, UINT message);
    void add(unsigned id, const std::wstring& path) { queue_.push_back({id, path}); }
    bool idle() const { return queue_.empty() && !mpv_; }
    // Begins with the queue, using a second libmpv instance that lasts until it is empty.
    void start();
    void shutdown();

    // Calls found(id, seconds) for each length that became known.
    template <typename Found>
    void handleEvents(Found found) {
        unsigned id;
        double seconds;
        while (nextResult(id, seconds)) found(id, seconds);
    }

private:
    struct Entry {
        unsigned id;
        std::wstring path;
    };
    bool nextResult(unsigned& id, double& seconds);
    void loadNext();

    HWND owner_ = nullptr;
    UINT message_ = 0;
    mpv_handle* mpv_ = nullptr;
    std::deque<Entry> queue_;
    unsigned currentId_ = 0;
};
