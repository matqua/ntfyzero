// SPDX-License-Identifier: MIT

#include "alert_service.h"

#include "alerts.h"
#include "asset_manager.h"
#include "logger.h"
#include "ui_format.h"
#include "util.h"

#include <algorithm>
#include <ctime>

namespace app {
namespace {

constexpr uint32_t kBannerMs = 6000;
constexpr uint32_t kHighBannerMs = 9000;
constexpr uint32_t kErrorPollMs = 1000;

core::UnixTime now_seconds() {
    return static_cast<core::UnixTime>(std::time(nullptr));
}

int local_minute_of_day(core::UnixTime now) {
    const std::time_t t = static_cast<std::time_t>(now);
    std::tm local{};
    localtime_r(&t, &local);
    return local.tm_hour * 60 + local.tm_min;
}

}  // namespace

AlertService::AlertService(viewmodel::BaseViewModel& view_model,
                           AssetManager& assets,
                           view::widgets::AlertBanner& banner)
    : view_model_(view_model), assets_(assets), banner_(banner) {
    error_timer_ = lv_timer_create(error_timer_cb, kErrorPollMs, this);
}

AlertService::~AlertService() {
    stop_repeat();
    if (error_timer_) {
        lv_timer_delete(error_timer_);
    }
}

void AlertService::on_new_messages(const std::vector<model::NewMessage>& messages) {
    auto& repo = view_model_.repo();
    const auto& global = repo.settings().alerts;
    const auto open_topic = view_model_.open_topic();
    core::AlertContext context;
    context.now = now_seconds();
    context.local_minute_of_day = local_minute_of_day(context.now);

    std::vector<core::AlertDecision> decisions;
    std::vector<int> priorities;
    for (const auto& item : messages) {
        const auto* sub = repo.find_subscription(item.key);
        const auto settings = core::resolve(global, sub ? sub->alerts : core::TopicAlertOverrides{});
        // Only a single topic's own view suppresses alerts; the all-topics inbox does not.
        context.topic_view_open = open_topic && !open_topic->empty() && *open_topic == item.key;
        decisions.push_back(core::decide(settings, item.message.event, item.message.priority, context));
        priorities.push_back(item.message.priority);
    }

    const auto batch = core::combine(decisions, priorities);
    if (batch.notified == 0) {
        return;
    }
    if (batch.sound_index >= 0) {
        const auto& d = decisions[static_cast<size_t>(batch.sound_index)];
        play(d.tone, d.volume);
    }
    if (batch.repeat_index >= 0) {
        const auto& d = decisions[static_cast<size_t>(batch.repeat_index)];
        start_repeat(d.tone, d.volume, d.repeat_interval_seconds);
    }
    if (batch.flash_priority > 0) {
        banner_.flash(batch.flash_priority);
    }
    if (batch.popup_index >= 0) {
        const auto& item = messages[static_cast<size_t>(batch.popup_index)];
        const auto* sub = repo.find_subscription(item.key);
        const auto label = sub ? sub->label() : item.message.topic;
        view::widgets::AlertBannerContent content;
        content.title = view::message_title(item.message, label);
        content.body = core::first_line(core::display_body(item.message));
        content.topic_label = label;
        content.tag_icons = view::tag_icons(item.message.tags);
        content.priority = item.message.priority;
        content.more = batch.notified - 1;
        content.topic_key = item.key;
        content.message_id = item.message.id;
        const uint32_t duration = repeating() ? 0
                                  : item.message.priority >= 4 ? kHighBannerMs
                                                               : kBannerMs;
        banner_.show(content, duration);
    }
}

void AlertService::preview_tone(const std::string& tone, int volume) {
    play(tone, volume);
}

void AlertService::test_alert(const std::string& topic_key, int priority) {
    auto& repo = view_model_.repo();
    const auto* sub = repo.find_subscription(topic_key);
    auto settings = core::resolve(repo.settings().alerts, sub ? sub->alerts : core::TopicAlertOverrides{});
    settings.muted_until = 0;
    settings.quiet_hours.enabled = false;
    core::AlertContext context;
    context.now = now_seconds();
    const auto d = core::decide(settings, core::EventType::Message, priority, context);
    if (!d.notify) {
        view_model_.toast(d.suppressed_by == core::AlertSuppression::BelowMinPriority
                              ? "Below the minimum priority: no alert"
                              : "Alerts are off: no alert",
                          viewmodel::ToastKind::Warning);
        return;
    }
    if (d.sound) {
        play(d.tone, d.volume);
    }
    if (d.flash) {
        banner_.flash(priority);
    }
    if (d.popup) {
        view::widgets::AlertBannerContent content;
        content.title = "Test alert";
        content.body = std::string(d.sound ? "Tone: " + d.tone + ", volume " + std::to_string(d.volume)
                                           : "No sound") +
                       (d.repeat ? ", repeats" : "");
        content.topic_label = sub ? sub->label() : "Global settings";
        content.priority = priority;
        banner_.show(content, kBannerMs);
    } else {
        view_model_.toast("Test alert: popup is off", viewmodel::ToastKind::Default);
    }
}

bool AlertService::acknowledge() {
    if (!repeating()) {
        return false;
    }
    stop_repeat();
    if (banner_.visible()) {
        banner_.show(banner_.content(), kBannerMs);  // now times out
    }
    return true;
}

void AlertService::play(const std::string& tone, int volume) {
    const auto path = assets_.resolve(std::filesystem::path("audio") / (core::known_tone(tone) + ".wav"));
    if (path.empty()) {
        LOG_WARN("tone not found: {}", tone);
        return;
    }
    audio_.play(path.string(), volume);
}

void AlertService::start_repeat(const std::string& tone, int volume, int interval_seconds) {
    repeat_tone_ = tone;
    repeat_volume_ = volume;
    const auto period = static_cast<uint32_t>(std::max(5, interval_seconds)) * 1000U;
    if (!repeat_timer_) {
        repeat_timer_ = lv_timer_create(repeat_timer_cb, period, this);
    } else {
        lv_timer_set_period(repeat_timer_, period);
        lv_timer_reset(repeat_timer_);
    }
}

void AlertService::stop_repeat() {
    if (repeat_timer_) {
        lv_timer_delete(repeat_timer_);
        repeat_timer_ = nullptr;
    }
}

void AlertService::repeat_timer_cb(lv_timer_t* timer) {
    if (auto* self = static_cast<AlertService*>(lv_timer_get_user_data(timer))) {
        self->play(self->repeat_tone_, self->repeat_volume_);
    }
}

void AlertService::error_timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<AlertService*>(lv_timer_get_user_data(timer));
    if (!self) {
        return;
    }
    const auto error = self->audio_.take_error();
    if (!error.empty()) {
        self->view_model_.toast("Sound: " + error, viewmodel::ToastKind::Warning, 4000);
    }
}

}  // namespace app
