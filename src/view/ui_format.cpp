// SPDX-License-Identifier: MIT

#include "ui_format.h"

#include "icons.h"
#include "util.h"

#include <cstdio>
#include <ctime>
#include <map>

namespace view {
namespace {

std::tm local(core::UnixTime time) {
    const std::time_t t = static_cast<std::time_t>(time);
    std::tm out{};
    localtime_r(&t, &out);
    return out;
}

std::string strftime_string(const char* format, const std::tm& tm) {
    char buffer[64];
    const auto n = std::strftime(buffer, sizeof(buffer), format, &tm);
    return std::string(buffer, n);
}

}  // namespace

std::string format_short_time(core::UnixTime time, core::UnixTime now) {
    if (time <= 0) {
        return {};
    }
    const auto t = local(time);
    const auto n = local(now);
    if (t.tm_year == n.tm_year && t.tm_yday == n.tm_yday) {
        return strftime_string("%H:%M", t);
    }
    if (t.tm_year == n.tm_year) {
        return strftime_string("%d %b", t);
    }
    return strftime_string("%d/%m/%y", t);
}

std::string format_long_time(core::UnixTime time) {
    if (time <= 0) {
        return {};
    }
    return strftime_string("%a %d %b %Y %H:%M", local(time));
}

std::string format_minute_of_day(int minute) {
    char buffer[8];
    std::snprintf(buffer, sizeof(buffer), "%02d:%02d", (minute / 60) % 24, minute % 60);
    return buffer;
}

const char* priority_name(int priority) {
    switch (priority) {
        case 1: return "min";
        case 2: return "low";
        case 4: return "high";
        case 5: return "urgent";
        default: return "default";
    }
}

lv_color_t priority_color(int priority, const ThemePalette& colors) {
    switch (priority) {
        case 1: return colors.text_disabled;
        case 2: return colors.info;
        case 4: return colors.warning;
        case 5: return colors.error;
        default: return colors.primary;
    }
}

const char* tag_icon(const std::string& tag) {
    static const std::map<std::string, const char*> kIcons = {
        {"warning", icon::kWarning},
        {"rotating_light", icon::kSiren},
        {"rotating-light", icon::kSiren},
        {"white_check_mark", icon::kCheckCircle},
        {"heavy_check_mark", icon::kCheck},
        {"check", icon::kCheck},
        {"x", icon::kXCircle},
        {"no_entry", icon::kXCircle},
        {"no_entry_sign", icon::kXCircle},
        {"tada", icon::kConfetti},
        {"partying_face", icon::kConfetti},
        {"skull", icon::kSkull},
        {"fire", icon::kFire},
        {"rocket", icon::kRocket},
        {"star", icon::kStar},
        {"heart", icon::kHeart},
        {"+1", icon::kThumbsUp},
        {"thumbsup", icon::kThumbsUp},
        {"-1", icon::kThumbsDown},
        {"thumbsdown", icon::kThumbsDown},
        {"bell", icon::kBell},
        {"loudspeaker", icon::kMegaphone},
        {"mega", icon::kMegaphone},
        {"lock", icon::kLockKey},
        {"key", icon::kKey},
        {"bug", icon::kBug},
        {"clock", icon::kClock},
        {"alarm_clock", icon::kClock},
        {"hourglass", icon::kHourglass},
        {"zap", icon::kLightning},
        {"floppy_disk", icon::kFloppyDisk},
        {"cake", icon::kCake},
        {"birthday", icon::kCake},
        {"information_source", icon::kInfo},
        {"question", icon::kQuestion},
        {"globe_with_meridians", icon::kGlobe},
        {"link", icon::kLink},
        {"envelope", icon::kEnvelope},
        {"email", icon::kEnvelope},
    };
    const auto it = kIcons.find(core::to_lower(tag));
    return it == kIcons.end() ? nullptr : it->second;
}

std::string tag_icons(const std::vector<std::string>& tags) {
    std::string out;
    for (const auto& tag : tags) {
        if (const char* glyph = tag_icon(tag)) {
            out += glyph;
        }
    }
    return out;
}

std::string tag_text(const std::vector<std::string>& tags) {
    std::string out;
    for (const auto& tag : tags) {
        if (!tag_icon(tag)) {
            out += (out.empty() ? "#" : " #") + tag;
        }
    }
    return out;
}

std::string message_title(const core::Message& message, const std::string& topic_label) {
    if (!message.title.empty()) {
        return single_line(message.title);
    }
    return topic_label;
}

core::UnixTime next_mute(core::UnixTime muted_until, core::UnixTime now) {
    const bool muted = muted_until != 0 && now < muted_until;
    if (!muted) {
        return now + 30 * 60;
    }
    if (muted_until == core::kMutedForever) {
        return 0;
    }
    const auto remaining = muted_until - now;
    if (remaining <= 30 * 60) {
        return now + 60 * 60;
    }
    if (remaining <= 60 * 60) {
        return now + 8 * 60 * 60;
    }
    return core::kMutedForever;
}

std::string mute_text(core::UnixTime muted_until, core::UnixTime now) {
    if (muted_until == 0 || now >= muted_until) {
        return {};
    }
    if (muted_until == core::kMutedForever) {
        return "Muted";
    }
    const auto remaining = muted_until - now;
    if (remaining < 60 * 60) {
        return "Muted " + std::to_string((remaining + 59) / 60) + " min";
    }
    return "Muted until " + strftime_string("%H:%M", local(muted_until));
}

std::string single_line(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out += (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
    }
    return out;
}

}  // namespace view
