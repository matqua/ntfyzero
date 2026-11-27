// SPDX-License-Identifier: MIT
// Version, licence, source link and where data is stored.

#pragma once

#include "form_screen.h"

namespace screen {

class AboutScreen : public FormScreen {
public:
    AboutScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    std::string help_name() const override { return "ABOUT"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;
};

}  // namespace screen
