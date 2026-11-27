// SPDX-License-Identifier: MIT
// Plays short sound files with miniaudio on a worker thread. play() never blocks the caller.
// The audio device is opened on first use; if that fails the error is reported once through
// take_error() and opening is retried at most once a minute.

#pragma once

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace platform {

class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();

    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;

    // volume 0..100 is an app-level gain; the system volume is not changed.
    void play(const std::string& path, int volume);
    void stop_all();

    // A new error since the last call, or "".
    std::string take_error();

private:
    struct Engine;
    struct Command {
        enum class Kind { Play, StopAll } kind{Kind::Play};
        std::string path;
        int volume{0};
    };

    void run();
    void report(const std::string& error);

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Command> queue_;
    bool stopping_{false};
    std::string error_;
    std::unique_ptr<Engine> engine_;  // worker thread only
    std::thread worker_;
};

}  // namespace platform
