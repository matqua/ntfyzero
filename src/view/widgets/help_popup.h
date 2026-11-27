/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_widget.h"

#include <string>
#include <vector>

namespace app {
class AssetManager;
}

namespace viewmodel {
class BaseViewModel;
}

namespace view::widgets {

struct HelpRow {
    std::string key;
    std::string action;
};

// Keyboard help for the current screen (fn+H). Scrolls with up/down when the rows do not fit.
class HelpPopup : public BaseWidgets {
public:
    HelpPopup(lv_obj_t* parent,
              viewmodel::BaseViewModel& view_model,
              app::AssetManager& assets);

    void build() override;
    void show(const std::string& page_name, const std::vector<HelpRow>& rows);
    void hide();
    bool visible() const;
    bool handle_key(uint32_t key);

private:
    void apply_theme();
    static void theme_observer_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* page_badge_{nullptr};
    lv_obj_t* rows_{nullptr};
    lv_obj_t* footer_{nullptr};
    std::vector<std::pair<lv_obj_t*, lv_obj_t*>> labels_;
};

}  // namespace view::widgets
