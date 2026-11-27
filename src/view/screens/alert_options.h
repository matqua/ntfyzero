// SPDX-License-Identifier: MIT
// Value steps and labels shared by the global and per-topic alert settings screens.

#pragma once

#include "alerts.h"
#include "ui_format.h"

#include <algorithm>
#include <string>
#include <vector>

namespace screen::alert_options {

inline std::string priority_label(int priority) {
    return std::to_string(priority) + " " + view::priority_name(priority);
}

// Cycles through the bundled tones; with allow_default, "" (the default tone) comes first.
inline std::string cycle_tone(const std::string& current, int delta, bool allow_default) {
    std::vector<std::string> options;
    if (allow_default) {
        options.emplace_back();
    }
    const auto& names = core::tone_names();
    options.insert(options.end(), names.begin(), names.end());
    int index = 0;
    for (size_t i = 0; i < options.size(); ++i) {
        if (options[i] == current) {
            index = static_cast<int>(i);
        }
    }
    const auto count = static_cast<int>(options.size());
    return options[static_cast<size_t>(((index + delta) % count + count) % count)];
}

inline std::string band_tone_label(const std::string& tone) {
    return tone.empty() ? "default" : core::known_tone(tone);
}

inline int step_volume(int volume, int delta) {
    return std::clamp((volume + 5) / 10 * 10 + delta * 10, 0, 100);
}

inline int step_interval(int seconds, int delta) {
    static const std::vector<int> kSteps{10, 15, 30, 60, 120, 300};
    int index = 0;
    for (size_t i = 0; i < kSteps.size(); ++i) {
        if (kSteps[i] <= seconds) {
            index = static_cast<int>(i);
        }
    }
    index = std::clamp(index + delta, 0, static_cast<int>(kSteps.size()) - 1);
    return kSteps[static_cast<size_t>(index)];
}

// 15-minute steps around the clock.
inline int step_minute(int minute, int delta) {
    return ((minute / 15 * 15 + delta * 15) % 1440 + 1440) % 1440;
}

}  // namespace screen::alert_options
