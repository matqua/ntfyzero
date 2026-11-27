// SPDX-License-Identifier: MIT

#include "alert_settings_screen.h"

#include "alert_options.h"
#include "alerts.h"
#include "text_edit_popup.h"
#include "ui_format.h"
#include "util.h"

namespace screen {

AlertSettingsScreen::AlertSettingsScreen(viewmodel::BaseViewModel& view_model,
                                         app::AssetManager& assets)
    : FormScreen(view_model, assets) {
    init();
}

core::GlobalAlertSettings& AlertSettingsScreen::settings() {
    return view_model().repo().settings().alerts;
}

void AlertSettingsScreen::build_form() {
    set_title("Alert settings");
    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {},
        {"Test", [&vm] { if (vm.alerts()) vm.alerts()->test_alert("", 3); }},
        {"Urgent", [&vm] { if (vm.alerts()) vm.alerts()->test_alert("", 5); }},
        {},
    }});
}

void AlertSettingsScreen::commit() {
    view_model().repo().mark_settings_dirty();
    view_model().notify_data_changed();
}

void AlertSettingsScreen::edit_time(const std::string& title, int* minute) {
    auto* editor = view::widgets::TextEditPopup::instance();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    options.title = title;
    options.initial = view::format_minute_of_day(*minute);
    options.hint = "24-hour time, e.g. 22:00";
    options.max_length = 5;
    editor->open(options, guarded([this, minute](const std::string& text) {
        const int parsed = core::parse_clock_time(text);
        if (parsed < 0) {
            view_model().toast("Not a time: use HH:MM", viewmodel::ToastKind::Error);
            return;
        }
        *minute = parsed;
        changed();
    }));
}

std::vector<FormRow> AlertSettingsScreen::rows() {
    auto& s = settings();
    auto& vm = view_model();
    const auto preview = [&vm, &s](const std::string& tone) {
        if (vm.alerts()) {
            vm.alerts()->preview_tone(tone.empty() ? s.tone : tone, s.volume);
        }
    };
    std::vector<FormRow> rows;
    rows.push_back({"h-delivery", "Delivery", "", nullptr, nullptr, true});
    rows.push_back({"enabled", "Alerts", on_off(s.alerts_enabled),
                    [&s](int) { s.alerts_enabled = !s.alerts_enabled; }});
    rows.push_back({"min", "Minimum priority", alert_options::priority_label(s.min_priority),
                    [&s](int d) { s.min_priority = cycle_index(s.min_priority - 1, d, 5) + 1; }});
    rows.push_back({"popup", "Popup", on_off(s.popup), [&s](int) { s.popup = !s.popup; }});
    rows.push_back({"flash", "Flash (high, urgent)", on_off(s.flash), [&s](int) { s.flash = !s.flash; }});

    rows.push_back({"h-sound", "Sound", "", nullptr, nullptr, true});
    rows.push_back({"sound", "Sound", on_off(s.sound_enabled),
                    [&s](int) { s.sound_enabled = !s.sound_enabled; }});
    rows.push_back({"tone", "Tone", core::known_tone(s.tone),
                    [&s](int d) { s.tone = alert_options::cycle_tone(core::known_tone(s.tone), d, false); },
                    [preview, &s] { preview(s.tone); }});
    rows.push_back({"volume", "Volume", std::to_string(s.volume) + "%",
                    [&s](int d) { s.volume = alert_options::step_volume(s.volume, d); },
                    [preview] { preview(""); }});
    rows.push_back({"by-priority", "Tone by priority", on_off(s.tones_by_priority),
                    [&s](int) { s.tones_by_priority = !s.tones_by_priority; }});
    if (s.tones_by_priority) {
        const auto band_row = [&](const char* id, const char* title, std::string* tone) {
            rows.push_back({id, title, alert_options::band_tone_label(*tone),
                            [tone](int d) { *tone = alert_options::cycle_tone(*tone, d, true); },
                            [preview, tone] { preview(*tone); }});
        };
        band_row("tone-normal", "  Priority 1-3", &s.priority_tones.normal);
        band_row("tone-high", "  Priority 4", &s.priority_tones.high);
        band_row("tone-urgent", "  Priority 5", &s.priority_tones.urgent);
    }
    rows.push_back({"repeat", "Repeat urgent", on_off(s.repeat_urgent),
                    [&s](int) { s.repeat_urgent = !s.repeat_urgent; }});
    if (s.repeat_urgent) {
        rows.push_back({"repeat-every", "  Every", std::to_string(s.repeat_interval_seconds) + " s",
                        [&s](int d) {
                            s.repeat_interval_seconds = alert_options::step_interval(s.repeat_interval_seconds, d);
                        }});
    }

    rows.push_back({"h-quiet", "Quiet hours", "", nullptr, nullptr, true});
    rows.push_back({"quiet", "Quiet hours", on_off(s.quiet_hours.enabled),
                    [&s](int) { s.quiet_hours.enabled = !s.quiet_hours.enabled; }});
    if (s.quiet_hours.enabled) {
        rows.push_back({"quiet-start", "  From", view::format_minute_of_day(s.quiet_hours.start_minute),
                        [&s](int d) { s.quiet_hours.start_minute = alert_options::step_minute(s.quiet_hours.start_minute, d); },
                        [this, &s] { edit_time("Quiet hours start", &s.quiet_hours.start_minute); }});
        rows.push_back({"quiet-end", "  Until", view::format_minute_of_day(s.quiet_hours.end_minute),
                        [&s](int d) { s.quiet_hours.end_minute = alert_options::step_minute(s.quiet_hours.end_minute, d); },
                        [this, &s] { edit_time("Quiet hours end", &s.quiet_hours.end_minute); }});
    }
    rows.push_back({"bypass", "Urgent ignores quiet/mute", on_off(s.urgent_bypass),
                    [&s](int) { s.urgent_bypass = !s.urgent_bypass; }});
    return rows;
}

std::vector<view::widgets::HelpRow> AlertSettingsScreen::help_rows() const {
    return {
        {"F/X", "Select setting"},
        {"Z/C", "Change value"},
        {"ENTER", "Change; on tones and volume: preview; on times: type"},
        {"6", "Test alert (priority 3)"},
        {"7", "Test alert (urgent)"},
        {"4 / ESC", "Back"},
        {"", "Topics can override these (topic list: A)"},
    };
}

}  // namespace screen
