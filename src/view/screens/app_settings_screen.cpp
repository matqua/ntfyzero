// SPDX-License-Identifier: MIT

#include "app_settings_screen.h"

#include "ui_fonts.h"
#include "util.h"

#include <algorithm>

namespace screen {
namespace {

const std::vector<int> kRetentionDays{1, 3, 7, 14, 30, 60, 90, 180, 365};
const std::vector<int> kMessagesPerTopic{50, 100, 200, 500, 1000, 2000};
const std::vector<int> kPreviewLimitKb{0, 256, 512, 1024, 2048, 5120, 10240, 20480};

std::string days_label(int days) {
    if (days == 365) {
        return "1 year";
    }
    return std::to_string(days) + (days == 1 ? " day" : " days");
}

std::string preview_label(int kb) {
    return kb <= 0 ? "Off" : core::format_size(static_cast<int64_t>(kb) * 1024);
}

std::vector<int> text_size_steps() {
    std::vector<int> steps;
    for (int step = core::kMinTextSize; step <= core::kMaxTextSize; ++step) {
        steps.push_back(step);
    }
    return steps;
}

const std::vector<int> kTextSizes = text_size_steps();

// Named by the main text size, which is 14 px at the default.
std::string text_size_label(int step) {
    const auto label = std::to_string(std::max(12, 14 + step)) + " px";
    return step == 0 ? label + " (default)" : label;
}

}  // namespace

AppSettingsScreen::AppSettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FormScreen(view_model, assets) {
    set_value_width(120);
    init();
}

AppSettingsScreen::~AppSettingsScreen() {
    if (prune_on_exit_) {
        view_model().request_prune();
    }
}

void AppSettingsScreen::build_form() {
    set_title("App settings");
    auto& vm = view_model();
    set_nav({{{"Back", [&vm] { vm.back(); }}, {}, {}, {}, {}}});
}

void AppSettingsScreen::commit() {
    view_model().repo().mark_settings_dirty();
    view_model().notify_data_changed();
}

std::vector<FormRow> AppSettingsScreen::rows() {
    auto& vm = view_model();
    auto& repo = vm.repo();
    auto& app = repo.settings().app;
    std::vector<FormRow> rows;

    rows.push_back({"theme", "Theme", vm.is_dark_mode() ? "Dark" : "Light",
                    [&vm](int) { vm.toggle_dark_mode(); }});
    rows.push_back({"text-size", "Text size", text_size_label(app.text_size), [&app](int d) {
                        app.text_size = core::step_choice(kTextSizes, app.text_size, d);
                        view::set_text_size(app.text_size);
                    }});
    const bool several_servers = repo.servers().size() > 1;
    rows.push_back({"server", "Default server", core::server_display_name(app.default_server),
                    several_servers ? std::function<void(int)>([&repo, &app](int d) {
                        const auto& servers = repo.servers();
                        int index = 0;
                        for (size_t i = 0; i < servers.size(); ++i) {
                            if (servers[i].url == app.default_server) {
                                index = static_cast<int>(i);
                            }
                        }
                        const auto count = static_cast<int>(servers.size());
                        repo.set_default_server(servers[static_cast<size_t>(cycle_index(index, d, count))].url);
                    })
                                    : nullptr,
                    several_servers ? nullptr : std::function<void()>([] {})});

    rows.push_back({"h-history", "History", "", nullptr, nullptr, true});
    rows.push_back({"retention", "Keep messages for", days_label(app.retention_days),
                    [this, &app](int d) {
                        app.retention_days = core::step_choice(kRetentionDays, app.retention_days, d);
                        prune_on_exit_ = true;
                    }});
    rows.push_back({"max", "Messages per topic", std::to_string(app.max_messages_per_topic),
                    [this, &app](int d) {
                        app.max_messages_per_topic =
                            core::step_choice(kMessagesPerTopic, app.max_messages_per_topic, d);
                        prune_on_exit_ = true;
                    }});

    rows.push_back({"h-attachments", "Attachments", "", nullptr, nullptr, true});
    rows.push_back({"preview", "Image preview limit", preview_label(app.attachment_max_kb),
                    [&app](int d) {
                        app.attachment_max_kb = core::step_choice(kPreviewLimitKb, app.attachment_max_kb, d);
                    }});
    return rows;
}

std::vector<view::widgets::HelpRow> AppSettingsScreen::help_rows() const {
    return {
        {"F/X", "Select setting"},
        {"Z/C", "Change value"},
        {"4 / ESC", "Back"},
        {"", "Text size changes the lists, messages and text entry"},
        {"", "Older or extra messages are removed after you leave this screen"},
        {"", "Images above the limit are not downloaded"},
    };
}

}  // namespace screen
