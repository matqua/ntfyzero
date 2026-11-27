/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_viewmodel.h"
#include "base_widget.h"

#include <array>
#include <functional>
#include <string>

namespace app {
class AssetManager;
}

namespace view::widgets {

// One of the five bottom-bar actions, triggered by keys 4-8.
struct NavAction {
    std::string label;  // empty: slot unused
    std::function<void()> on_press;
    bool enabled{true};
};

using NavActions = std::array<NavAction, 5>;

class NavBar : public BaseWidgets {
public:
    NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~NavBar() override;

    void build() override;
    void set_actions(NavActions actions);
    void set_label(size_t index, const std::string& label);
    void set_enabled(size_t index, bool enabled);

private:
    struct Slot {
        lv_obj_t* button{nullptr};
        lv_obj_t* key{nullptr};
        lv_obj_t* label{nullptr};
    };

    void refresh();
    void apply_theme();
    static void clicked_cb(lv_event_t* event);
    static void theme_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    std::array<Slot, 5> slots_{};
    NavActions actions_{};
};

}  // namespace view::widgets
