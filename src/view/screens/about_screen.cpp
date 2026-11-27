// SPDX-License-Identifier: MIT

#include "about_screen.h"

#include "http.h"

namespace screen {
namespace {

constexpr const char* kSourceUrl = "https://github.com/matqua/ntfyzero";

}  // namespace

AboutScreen::AboutScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FormScreen(view_model, assets) {
    set_value_width(190);
    init();
}

void AboutScreen::build_form() {
    set_title("About");
    auto& vm = view_model();
    set_nav({{{"Back", [&vm] { vm.back(); }}, {}, {}, {}, {}}});
    select_row("source");
}

std::vector<FormRow> AboutScreen::rows() {
    auto& vm = view_model();
    const auto& paths = vm.repo().paths();
    const auto open_url = [&vm](const std::string& url, const std::string& label) {
        return [&vm, url, label] {
            model::NavEntry entry{model::AppPage::UrlView};
            entry.text = url;
            entry.label = label;
            vm.navigate(entry);
        };
    };
    std::vector<FormRow> rows;
    rows.push_back({"version", "Version", net::app_version()});
    rows.push_back({"license", "License", "MIT"});
    rows.push_back({"source", "Source code", "github.com/matqua/ntfyzero", nullptr,
                    open_url(kSourceUrl, "Source code")});
    rows.push_back({"ntfy", "ntfy", "ntfy.sh", nullptr, open_url("https://ntfy.sh", "ntfy")});
    rows.push_back({"h-data", "Stored on this device", "", nullptr, nullptr, true});
    rows.push_back({"config", "Settings, logins", paths.config_dir.string(), nullptr, nullptr, false, true});
    rows.push_back({"data", "Messages", paths.data_dir.string(), nullptr, nullptr, false, true});
    rows.push_back({"plain", "Logins are not encrypted", "", nullptr, nullptr, false, true});
    return rows;
}

std::vector<view::widgets::HelpRow> AboutScreen::help_rows() const {
    return {
        {"F/X", "Select link"},
        {"ENTER", "Show link as text and QR code"},
        {"4 / ESC", "Back"},
    };
}

}  // namespace screen
