// SPDX-License-Identifier: MIT
// A URL or text value shown as text and as a QR code (the device has no browser or clipboard).

#pragma once

#include "base_screen.h"

#include <string>

namespace screen {

class UrlScreen : public BaseScreen {
public:
    UrlScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~UrlScreen() override;

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "LINK"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void toggle_zoom();

    std::string text_;
    std::string caption_;
    lv_obj_t* scroll_{nullptr};
    lv_obj_t* zoom_{nullptr};
    bool can_zoom_{false};
};

}  // namespace screen
