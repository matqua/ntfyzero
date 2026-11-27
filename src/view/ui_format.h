// SPDX-License-Identifier: MIT
// Display formatting shared by screens.

#pragma once

#include "theme.h"
#include "types.h"

#include <string>
#include <vector>

namespace view {

// "14:03" today, "27 Nov" this year, "27/11/25" otherwise.
std::string format_short_time(core::UnixTime time, core::UnixTime now);
// "Thu 27 Nov 2026 14:03".
std::string format_long_time(core::UnixTime time);
// "14:03" for a minute of the day.
std::string format_minute_of_day(int minute);

const char* priority_name(int priority);  // "min", "low", "default", "high", "urgent"
lv_color_t priority_color(int priority, const ThemePalette& colors);

// A Phosphor icon for well-known ntfy tag names, or nullptr.
const char* tag_icon(const std::string& tag);
// Icons for the tags that have one, concatenated.
std::string tag_icons(const std::vector<std::string>& tags);
// Tags without an icon, as "#a #b".
std::string tag_text(const std::vector<std::string>& tags);

// Title shown for a message: its title, else the topic label.
std::string message_title(const core::Message& message, const std::string& topic_label);

// Mute presets: off, 30 min, 1 h, 8 h, until re-enabled. Returns the next muted_until value.
core::UnixTime next_mute(core::UnixTime muted_until, core::UnixTime now);
// "Muted 25 min", "Muted until 18:00", "Muted", or "" when not muted.
std::string mute_text(core::UnixTime muted_until, core::UnixTime now);

// Replaces newlines and tabs with spaces (for single-line labels).
std::string single_line(const std::string& text);

}  // namespace view
