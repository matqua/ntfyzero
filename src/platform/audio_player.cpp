// SPDX-License-Identifier: MIT

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_MP3
#define MA_NO_FLAC
#include "miniaudio/miniaudio.h"

#include "audio_player.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <list>
#include <utility>

namespace platform {
namespace {

using Clock = std::chrono::steady_clock;
constexpr auto kRetryInterval = std::chrono::seconds(60);
constexpr auto kCleanupInterval = std::chrono::milliseconds(200);
constexpr size_t kMaxSounds = 8;

}  // namespace

struct AudioPlayer::Engine {
    ma_engine engine{};
    bool ready{false};
    bool attempted{false};
    Clock::time_point last_attempt{};
    std::list<std::unique_ptr<ma_sound>> sounds;
    std::string last_error;

    ~Engine() {
        clear();
        if (ready) {
            ma_engine_uninit(&engine);
        }
    }

    // Returns "" when the engine is ready.
    std::string ensure() {
        if (ready) {
            return "";
        }
        const auto now = Clock::now();
        if (attempted && now - last_attempt < kRetryInterval) {
            return last_error.empty() ? "audio unavailable" : last_error;
        }
        attempted = true;
        last_attempt = now;
        const ma_result result = ma_engine_init(nullptr, &engine);
        if (result != MA_SUCCESS) {
            return std::string("cannot open audio device: ") + ma_result_description(result);
        }
        ready = true;
        return "";
    }

    void cleanup_finished() {
        for (auto it = sounds.begin(); it != sounds.end();) {
            if (!ma_sound_is_playing(it->get()) || ma_sound_at_end(it->get())) {
                ma_sound_uninit(it->get());
                it = sounds.erase(it);
            } else {
                ++it;
            }
        }
    }

    void clear() {
        for (auto& sound : sounds) {
            ma_sound_stop(sound.get());
            ma_sound_uninit(sound.get());
        }
        sounds.clear();
    }

    std::string play(const std::string& path, int volume) {
        if (auto error = ensure(); !error.empty()) {
            return error;
        }
        cleanup_finished();
        while (sounds.size() >= kMaxSounds) {
            ma_sound_stop(sounds.front().get());
            ma_sound_uninit(sounds.front().get());
            sounds.pop_front();
        }
        auto sound = std::make_unique<ma_sound>();
        const ma_result result = ma_sound_init_from_file(
            &engine, path.c_str(), MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr,
            nullptr, sound.get());
        if (result != MA_SUCCESS) {
            return "cannot play " + path + ": " + ma_result_description(result);
        }
        ma_sound_set_volume(sound.get(), static_cast<float>(std::clamp(volume, 0, 100)) / 100.0F);
        ma_sound_start(sound.get());
        sounds.push_back(std::move(sound));
        return "";
    }
};

AudioPlayer::AudioPlayer() : worker_([this] { run(); }) {}

AudioPlayer::~AudioPlayer() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void AudioPlayer::play(const std::string& path, int volume) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back({Command::Kind::Play, path, volume});
    }
    wake_.notify_one();
}

void AudioPlayer::stop_all() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.clear();
        queue_.push_back({Command::Kind::StopAll, "", 0});
    }
    wake_.notify_one();
}

std::string AudioPlayer::take_error() {
    std::lock_guard<std::mutex> lock(mutex_);
    return std::exchange(error_, std::string());
}

void AudioPlayer::report(const std::string& error) {
    // The same failure is reported once, not on every alert.
    if (error.empty() || error == engine_->last_error) {
        return;
    }
    engine_->last_error = error;
    std::fprintf(stderr, "ntfyzero audio: %s\n", error.c_str());
    std::lock_guard<std::mutex> lock(mutex_);
    error_ = error;
}

void AudioPlayer::run() {
    engine_ = std::make_unique<Engine>();
    for (;;) {
        Command command;
        bool have_command = false;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            const auto ready = [this] { return stopping_ || !queue_.empty(); };
            if (engine_->sounds.empty()) {
                wake_.wait(lock, ready);
            } else {
                wake_.wait_for(lock, kCleanupInterval, ready);
            }
            if (stopping_) {
                break;
            }
            if (!queue_.empty()) {
                command = std::move(queue_.front());
                queue_.pop_front();
                have_command = true;
            }
        }
        if (!have_command) {
            engine_->cleanup_finished();
            continue;
        }
        if (command.kind == Command::Kind::StopAll) {
            engine_->clear();
        } else {
            const auto error = engine_->play(command.path, command.volume);
            if (error.empty()) {
                engine_->last_error.clear();
            } else {
                report(error);
            }
        }
    }
    engine_.reset();
}

}  // namespace platform
