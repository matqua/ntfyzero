// SPDX-License-Identifier: MIT
// Turns live messages into alerts: resolves each topic's settings against the global ones,
// decides per message (core::decide), then plays one tone, shows one banner and flashes once
// for the batch. Repeats the tone of an urgent message until a key press when asked to.

#pragma once

#include "alert_banner.h"
#include "audio_player.h"
#include "base_viewmodel.h"

#include "lvgl.h"

#include <string>

namespace app {

class AssetManager;

class AlertService : public viewmodel::AlertSink {
public:
    AlertService(viewmodel::BaseViewModel& view_model,
                 AssetManager& assets,
                 view::widgets::AlertBanner& banner);
    ~AlertService() override;

    AlertService(const AlertService&) = delete;
    AlertService& operator=(const AlertService&) = delete;

    void on_new_messages(const std::vector<model::NewMessage>& messages) override;
    void preview_tone(const std::string& tone, int volume) override;
    void test_alert(const std::string& topic_key, int priority) override;

    // A key press acknowledges a repeating alert. Returns true when one was repeating.
    bool acknowledge();
    bool repeating() const { return repeat_timer_ != nullptr; }

private:
    void play(const std::string& tone, int volume);
    void start_repeat(const std::string& tone, int volume, int interval_seconds);
    void stop_repeat();
    static void repeat_timer_cb(lv_timer_t* timer);
    static void error_timer_cb(lv_timer_t* timer);

    viewmodel::BaseViewModel& view_model_;
    AssetManager& assets_;
    view::widgets::AlertBanner& banner_;
    platform::AudioPlayer audio_;
    lv_timer_t* repeat_timer_{nullptr};
    lv_timer_t* error_timer_{nullptr};
    std::string repeat_tone_;
    int repeat_volume_{0};
};

}  // namespace app
