// SPDX-License-Identifier: MIT
// Settings menu: alerts, theme, servers, app settings, about.

#pragma once

#include "form_screen.h"

namespace screen {

class SettingsScreen : public FormScreen {
public:
    SettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    std::string help_name() const override { return "SETTINGS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;
};

}  // namespace screen
