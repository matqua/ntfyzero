// SPDX-License-Identifier: MIT
// App settings: theme, default server, message retention and the image preview limit.
// Shorter retention is applied after leaving the screen, so stepping past a value deletes nothing.

#pragma once

#include "form_screen.h"

namespace screen {

class AppSettingsScreen : public FormScreen {
public:
    AppSettingsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~AppSettingsScreen() override;

    std::string help_name() const override { return "APP"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;
    void commit() override;

private:
    bool prune_on_exit_{false};
};

}  // namespace screen
