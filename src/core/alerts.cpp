// SPDX-License-Identifier: MIT

#include "alerts.h"

#include <algorithm>

namespace core {

const std::vector<std::string>& tone_names() {
    static const std::vector<std::string> names{"chime", "ding", "pips", "alarm"};
    return names;
}

const std::string& known_tone(const std::string& name) {
    for (const auto& tone : tone_names()) {
        if (tone == name) {
            return tone;
        }
    }
    return tone_names().front();
}

EffectiveAlertSettings resolve(const GlobalAlertSettings& global,
                               const TopicAlertOverrides& topic) {
    EffectiveAlertSettings e;
    e.alerts_enabled = topic.alerts_enabled.value_or(global.alerts_enabled);
    e.min_priority = topic.min_priority.value_or(global.min_priority);
    e.muted_until = topic.muted_until;

    e.sound_enabled = global.sound_enabled;
    e.tone = global.tone;
    if (topic.sound) {
        e.sound_enabled = topic.sound->enabled;
        if (!topic.sound->tone.empty()) {
            e.tone = topic.sound->tone;
        }
    }

    e.tones_by_priority = global.tones_by_priority;
    e.priority_tones = global.priority_tones;
    if (topic.priority_tones) {
        e.tones_by_priority = true;
        e.priority_tones = *topic.priority_tones;
    }

    e.volume = topic.volume.value_or(global.volume);
    e.popup = topic.popup.value_or(global.popup);
    e.flash = topic.flash.value_or(global.flash);
    e.repeat_urgent = topic.repeat_urgent.value_or(global.repeat_urgent);
    e.repeat_interval_seconds = global.repeat_interval_seconds;
    e.quiet_hours = global.quiet_hours;
    e.urgent_bypass = topic.urgent_bypass.value_or(global.urgent_bypass);
    return e;
}

bool in_quiet_hours(const QuietHours& quiet, int minute) {
    if (!quiet.enabled || quiet.start_minute == quiet.end_minute) {
        return false;
    }
    if (quiet.start_minute < quiet.end_minute) {
        return minute >= quiet.start_minute && minute < quiet.end_minute;
    }
    // Spans midnight, e.g. 22:00-07:00.
    return minute >= quiet.start_minute || minute < quiet.end_minute;
}

std::string tone_for_priority(const EffectiveAlertSettings& settings, int priority) {
    if (settings.tones_by_priority) {
        const std::string* band_tone = nullptr;
        switch (priority_band(priority)) {
            case PriorityBand::Normal: band_tone = &settings.priority_tones.normal; break;
            case PriorityBand::High: band_tone = &settings.priority_tones.high; break;
            case PriorityBand::Urgent: band_tone = &settings.priority_tones.urgent; break;
        }
        if (band_tone && !band_tone->empty()) {
            return *band_tone;
        }
    }
    return settings.tone;
}

AlertDecision decide(const EffectiveAlertSettings& settings,
                     EventType event,
                     int priority,
                     const AlertContext& context) {
    AlertDecision d;
    if (event != EventType::Message) {
        d.suppressed_by = AlertSuppression::NotAMessage;
        return d;
    }
    if (context.replayed_history) {
        d.suppressed_by = AlertSuppression::ReplayedHistory;
        return d;
    }
    if (context.topic_view_open) {
        d.suppressed_by = AlertSuppression::TopicViewOpen;
        return d;
    }
    if (!settings.alerts_enabled) {
        d.suppressed_by = AlertSuppression::Disabled;
        return d;
    }
    if (priority < settings.min_priority) {
        d.suppressed_by = AlertSuppression::BelowMinPriority;
        return d;
    }

    const bool bypass = priority >= 5 && settings.urgent_bypass;
    const bool muted = settings.muted_until != 0 && context.now < settings.muted_until;
    if (muted && !bypass) {
        d.suppressed_by = AlertSuppression::Muted;
        return d;
    }

    d.notify = true;
    d.popup = settings.popup;
    d.quiet_hours = in_quiet_hours(settings.quiet_hours, context.local_minute_of_day) && !bypass;
    if (!d.quiet_hours) {
        d.sound = settings.sound_enabled && settings.volume > 0;
        d.flash = settings.flash && priority >= 4;
        d.repeat = d.sound && settings.repeat_urgent && priority >= 5;
    }
    if (d.sound) {
        d.tone = tone_for_priority(settings, priority);
        d.volume = settings.volume;
    }
    if (d.repeat) {
        d.repeat_interval_seconds = settings.repeat_interval_seconds;
    }
    return d;
}

BatchAlert combine(const std::vector<AlertDecision>& decisions, const std::vector<int>& priorities) {
    BatchAlert batch;
    const auto better = [&](int candidate, int current) {
        return current < 0 || priorities[candidate] >= priorities[current];
    };
    const auto count = static_cast<int>(std::min(decisions.size(), priorities.size()));
    for (int i = 0; i < count; ++i) {
        const auto& d = decisions[i];
        if (!d.notify) {
            continue;
        }
        ++batch.notified;
        if (d.popup && better(i, batch.popup_index)) {
            batch.popup_index = i;
        }
        if (d.sound && better(i, batch.sound_index)) {
            batch.sound_index = i;
        }
        if (d.repeat && better(i, batch.repeat_index)) {
            batch.repeat_index = i;
        }
        if (d.flash) {
            batch.flash_priority = std::max(batch.flash_priority, priorities[i]);
        }
    }
    return batch;
}

}  // namespace core
