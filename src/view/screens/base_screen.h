/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_viewmodel.h"
#include "help_popup.h"
#include "navbar.h"
#include "titlebar.h"
#include "lvgl.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace app {
class AssetManager;
}

namespace screen {

class BaseScreen {
public:
    BaseScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    virtual ~BaseScreen();

    BaseScreen(const BaseScreen&) = delete;
    BaseScreen& operator=(const BaseScreen&) = delete;

    void init();
    lv_obj_t* root() const;

    // Keys not handled by the shell. F/Z/X/C arrive as arrow keys. Return true when consumed;
    // unconsumed 4-8 trigger the nav bar. ESC is delivered on press.
    virtual bool on_key(uint32_t key);

    virtual std::string help_name() const = 0;
    virtual std::vector<view::widgets::HelpRow> help_rows() const;

protected:
    virtual void build_content(lv_obj_t* content) = 0;
    // Called after build and whenever repository data changes.
    virtual void on_data_changed() {}

    viewmodel::BaseViewModel& view_model();
    app::AssetManager& assets();
    void set_title(const std::string& title);
    void set_nav(view::widgets::NavActions actions);
    view::widgets::NavBar& nav_bar() { return *nav_bar_; }

    // Wraps a callback so it does nothing once this screen is gone.
    template <typename Fn>
    auto guarded(Fn fn) {
        std::weak_ptr<int> alive = alive_;
        return [alive, fn](auto&&... args) {
            if (alive.lock()) {
                fn(std::forward<decltype(args)>(args)...);
            }
        };
    }

    // Help rows for the nav bar actions, in key order.
    std::vector<view::widgets::HelpRow> nav_help_rows() const;

private:
    static void data_changed_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* root_{nullptr};
    lv_obj_t* content_{nullptr};
    std::unique_ptr<view::widgets::TitleBar> title_bar_;
    std::unique_ptr<view::widgets::NavBar> nav_bar_;
    view::widgets::NavActions nav_actions_{};
    std::shared_ptr<int> alive_{std::make_shared<int>(0)};
};

}  // namespace screen
