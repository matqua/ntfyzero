// SPDX-License-Identifier: MIT
// Alert rules (PLAN section 4): resolve per-topic overrides against global settings, then decide
// how to alert for one event.

#pragma once

#include "types.h"

#include <string>
#include <vector>

namespace core {

// Global settings with a topic's overrides applied. Every field is concrete.
struct EffectiveAlertSettings {
    bool alerts_enabled{true};
    int min_priority{1};
    UnixTime muted_until{0};
    bool sound_enabled{true};
    std::string tone;
    bool tones_by_priority{true};
    PriorityTones priority_tones;
    int volume{80};
    bool popup{true};
    bool flash{true};
    bool repeat_urgent{false};
    int repeat_interval_seconds{30};
    QuietHours quiet_hours;
    bool urgent_bypass{true};
};

// Bundled tone names (assets/audio/<name>.wav). The first is the fallback for unknown names.
const std::vector<std::string>& tone_names();
// name when it is a bundled tone, else the fallback.
const std::string& known_tone(const std::string& name);

EffectiveAlertSettings resolve(const GlobalAlertSettings& global,
                               const TopicAlertOverrides& topic);

// UI and delivery context for one event.
struct AlertContext {
    UnixTime now{0};
    int local_minute_of_day{0};  // 0..1439, local time, for quiet hours
    bool topic_view_open{false}; // the message list or detail for this topic is on screen
    bool replayed_history{false}; // part of the history fetched on first subscribe
};

enum class AlertSuppression {
    None,
    NotAMessage,     // message_clear, message_delete, keepalive, ...
    ReplayedHistory,
    TopicViewOpen,
    Disabled,
    BelowMinPriority,
    Muted,
};

struct AlertDecision {
    bool notify{false};  // count as an alert at all (popup and/or sound and/or flash)
    bool sound{false};
    std::string tone;
    int volume{0};
    bool popup{false};
    bool flash{false};
    bool repeat{false};
    int repeat_interval_seconds{0};
    bool quiet_hours{false};  // quiet hours suppressed sound, flash and repeat
    AlertSuppression suppressed_by{AlertSuppression::None};
};

bool in_quiet_hours(const QuietHours& quiet, int local_minute_of_day);

// The tone for a priority: the band tone when by-priority tones are on and that band has one,
// otherwise the default tone.
std::string tone_for_priority(const EffectiveAlertSettings& settings, int priority);

AlertDecision decide(const EffectiveAlertSettings& settings,
                     EventType event,
                     int priority,
                     const AlertContext& context);

// Several messages can arrive together. One sound, one banner and one flash cover the batch.
struct BatchAlert {
    int notified{0};      // messages that alert at all
    int popup_index{-1};  // message shown in the banner
    int sound_index{-1};  // message whose tone plays
    int repeat_index{-1}; // message whose tone repeats until acknowledged
    int flash_priority{0};  // 0: no flash
};

// decisions[i] belongs to a message of priorities[i], in arrival order. Each choice prefers the
// highest priority, then the latest message.
BatchAlert combine(const std::vector<AlertDecision>& decisions, const std::vector<int>& priorities);

}  // namespace core
