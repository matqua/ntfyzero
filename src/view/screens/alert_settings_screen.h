// SPDX-License-Identifier: MIT
// Global alert settings (PLAN section 4, "Global" column). Changes apply and save immediately.

#pragma once

#include "form_screen.h"

namespace screen {

class AlertSettingsScreen : public FormScreen {
public:
    AlertSettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    std::string help_name() const override { return "ALERTS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;
    void commit() override;

private:
    core::GlobalAlertSettings& settings();
    void edit_time(const std::string& title, int* minute);
};

}  // namespace screen
