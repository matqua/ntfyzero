// SPDX-License-Identifier: MIT

#include "topic_alerts_screen.h"

#include "alert_options.h"
#include "alerts.h"
#include "ui_format.h"

#include <ctime>
#include <optional>

namespace screen {
namespace {

core::UnixTime now_seconds() {
    return static_cast<core::UnixTime>(std::time(nullptr));
}

std::string inherit(const std::string& global_value) {
    return "Inherit (" + global_value + ")";
}

// Inherit -> On -> Off.
void cycle_bool(std::optional<bool>& value, int delta) {
    const std::optional<bool> order[] = {std::nullopt, true, false};
    int index = !value ? 0 : (*value ? 1 : 2);
    value = order[cycle_index(index, delta, 3)];
}

std::string bool_label(const std::optional<bool>& value, bool global) {
    return value ? FormScreen::on_off(*value) : inherit(FormScreen::on_off(global));
}

// Inherit -> 1..5.
void cycle_priority(std::optional<int>& value, int delta) {
    const int index = value ? *value : 0;
    const int next = cycle_index(index, delta, 6);
    value = next == 0 ? std::nullopt : std::optional<int>(next);
}

// Inherit -> 0, 10, ... 100.
void cycle_volume(std::optional<int>& value, int delta) {
    const int index = value ? (*value + 5) / 10 + 1 : 0;
    const int next = cycle_index(index, delta, 12);
    value = next == 0 ? std::nullopt : std::optional<int>((next - 1) * 10);
}

// Inherit -> Off -> On with the global tone -> On with each tone.
void cycle_sound(std::optional<core::SoundChoice>& value, int delta) {
    std::vector<std::optional<core::SoundChoice>> order{std::nullopt, core::SoundChoice{false, ""},
                                                        core::SoundChoice{true, ""}};
    for (const auto& tone : core::tone_names()) {
        order.push_back(core::SoundChoice{true, tone});
    }
    int index = 0;
    for (size_t i = 0; i < order.size(); ++i) {
        if (order[i] == value) {
            index = static_cast<int>(i);
        }
    }
    value = order[static_cast<size_t>(cycle_index(index, delta, static_cast<int>(order.size())))];
}

std::string sound_label(const std::optional<core::SoundChoice>& value,
                        const core::GlobalAlertSettings& global) {
    if (!value) {
        return inherit(global.sound_enabled ? core::known_tone(global.tone) : "off");
    }
    if (!value->enabled) {
        return "Off";
    }
    return value->tone.empty() ? "On, global tone" : core::known_tone(value->tone);
}

}  // namespace

TopicAlertsScreen::TopicAlertsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FormScreen(view_model, assets), key_(view_model.nav().topic_key) {
    if (const auto* sub = view_model.repo().find_subscription(key_)) {
        overrides_ = sub->alerts;
    }
    init();
}

void TopicAlertsScreen::build_form() {
    const auto* sub = view_model().repo().find_subscription(key_);
    set_title(sub ? "Alerts: " + sub->label() : "Topic alerts");
    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {},
        {"Test", [this] { test(3); }},
        {"Urgent", [this] { test(5); }},
        {"Reset", [this] { reset(); }},
    }});
}

void TopicAlertsScreen::commit() {
    auto& repo = view_model().repo();
    if (!repo.find_subscription(key_)) {
        return;
    }
    repo.set_alert_overrides(key_, overrides_);
    view_model().notify_data_changed();
}

void TopicAlertsScreen::reset() {
    const auto muted_until = overrides_.muted_until;  // mute is not a global setting
    overrides_ = {};
    overrides_.muted_until = muted_until;
    changed();
    view_model().toast("Using global alert settings", viewmodel::ToastKind::Success);
}

void TopicAlertsScreen::test(int priority) {
    if (auto* alerts = view_model().alerts()) {
        alerts->test_alert(key_, priority);
    }
}

std::vector<FormRow> TopicAlertsScreen::rows() {
    if (!view_model().repo().find_subscription(key_)) {
        return {{"gone", "This topic was removed", "", nullptr, nullptr, true}};
    }
    const auto& g = view_model().repo().settings().alerts;
    auto& o = overrides_;
    auto& vm = view_model();
    const auto preview = [this, &vm](const std::string& band_tone) {
        if (!vm.alerts()) {
            return;
        }
        const auto* sub = vm.repo().find_subscription(key_);
        if (!sub) {
            return;
        }
        const auto effective = core::resolve(vm.repo().settings().alerts, overrides_);
        vm.alerts()->preview_tone(band_tone.empty() ? effective.tone : band_tone, effective.volume);
    };

    std::vector<FormRow> rows;
    const auto now = now_seconds();
    const auto mute = view::mute_text(o.muted_until, now);
    rows.push_back({"mute", "Mute", mute.empty() ? "Off" : mute, [&o, now](int d) {
                        o.muted_until = d > 0 ? view::next_mute(o.muted_until, now) : 0;
                    }});
    rows.push_back({"enabled", "Alerts", bool_label(o.alerts_enabled, g.alerts_enabled),
                    [&o](int d) { cycle_bool(o.alerts_enabled, d); }});
    rows.push_back({"min", "Minimum priority",
                    o.min_priority ? alert_options::priority_label(*o.min_priority)
                                   : inherit(alert_options::priority_label(g.min_priority)),
                    [&o](int d) { cycle_priority(o.min_priority, d); }});
    rows.push_back({"popup", "Popup", bool_label(o.popup, g.popup), [&o](int d) { cycle_bool(o.popup, d); }});
    rows.push_back({"flash", "Flash (high, urgent)", bool_label(o.flash, g.flash),
                    [&o](int d) { cycle_bool(o.flash, d); }});
    rows.push_back({"sound", "Sound", sound_label(o.sound, g), [&o](int d) { cycle_sound(o.sound, d); },
                    [preview] { preview(""); }});
    rows.push_back({"volume", "Volume",
                    o.volume ? std::to_string(*o.volume) + "%" : inherit(std::to_string(g.volume) + "%"),
                    [&o](int d) { cycle_volume(o.volume, d); }, [preview] { preview(""); }});
    rows.push_back({"by-priority", "Tone by priority",
                    o.priority_tones ? "Custom" : inherit(on_off(g.tones_by_priority)),
                    [&o, &g](int) {
                        if (o.priority_tones) {
                            o.priority_tones.reset();
                        } else {
                            o.priority_tones = g.priority_tones;
                        }
                    }});
    if (o.priority_tones) {
        const auto band_row = [&](const char* id, const char* title, std::string* tone) {
            rows.push_back({id, title, alert_options::band_tone_label(*tone),
                            [tone](int d) { *tone = alert_options::cycle_tone(*tone, d, true); },
                            [preview, tone] { preview(*tone); }});
        };
        band_row("tone-normal", "  Priority 1-3", &o.priority_tones->normal);
        band_row("tone-high", "  Priority 4", &o.priority_tones->high);
        band_row("tone-urgent", "  Priority 5", &o.priority_tones->urgent);
    }
    rows.push_back({"repeat", "Repeat urgent", bool_label(o.repeat_urgent, g.repeat_urgent),
                    [&o](int d) { cycle_bool(o.repeat_urgent, d); }});
    rows.push_back({"bypass", "Urgent ignores quiet/mute", bool_label(o.urgent_bypass, g.urgent_bypass),
                    [&o](int d) { cycle_bool(o.urgent_bypass, d); }});
    return rows;
}

std::vector<view::widgets::HelpRow> TopicAlertsScreen::help_rows() const {
    return {
        {"F/X", "Select setting"},
        {"Z/C", "Change value (Inherit uses the global value)"},
        {"ENTER", "Change; on sound, volume and tones: preview"},
        {"6", "Test alert (priority 3)"},
        {"7", "Test alert (urgent)"},
        {"8", "Reset to global (keeps mute)"},
        {"4 / ESC", "Back"},
    };
}

}  // namespace screen
