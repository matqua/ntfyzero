// SPDX-License-Identifier: MIT

#include "settings_screen.h"

#include "icons.h"

namespace screen {

SettingsScreen::SettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FormScreen(view_model, assets) {
    init();
}

void SettingsScreen::build_form() {
    set_title("Settings");
    auto& vm = view_model();
    set_nav({{{"Back", [&vm] { vm.back(); }}, {}, {}, {}, {}}});
}

std::vector<FormRow> SettingsScreen::rows() {
    auto& vm = view_model();
    const auto open = [&vm](model::AppPage page) { return [&vm, page] { vm.navigate({page}); }; };
    const auto& alerts = vm.repo().settings().alerts;
    std::vector<FormRow> rows;
    rows.push_back({"alerts", std::string(view::icon::kBell) + "  Alerts",
                    alerts.alerts_enabled ? "On" : "Off", nullptr, open(model::AppPage::AlertSettings)});
    rows.push_back({"theme", "Theme", vm.is_dark_mode() ? "Dark" : "Light",
                    [&vm](int) { vm.toggle_dark_mode(); }});
    rows.push_back({"servers", "Servers", std::to_string(vm.repo().servers().size()), nullptr,
                    open(model::AppPage::ServerList)});
    rows.push_back({"app", "App settings", "", nullptr, open(model::AppPage::AppSettings)});
    rows.push_back({"about", "About", "", nullptr, open(model::AppPage::About)});
    return rows;
}

std::vector<view::widgets::HelpRow> SettingsScreen::help_rows() const {
    return {
        {"F/X", "Select"},
        {"ENTER", "Open"},
        {"Z/C", "Change theme"},
        {"4 / ESC", "Back"},
    };
}

}  // namespace screen
