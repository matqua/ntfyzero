/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "asset_manager.h"
#include "base_screen.h"
#include "base_viewmodel.h"
#include "lvgl.h"

#include <memory>

namespace app {

// Builds the screen for the current navigation entry. Screen switches are deferred with
// lv_async_call so a screen is never deleted from inside one of its own callbacks.
class ScreenManager {
public:
    ScreenManager(viewmodel::BaseViewModel& view_model, AssetManager& assets);
    ~ScreenManager();

    ScreenManager(const ScreenManager&) = delete;
    ScreenManager& operator=(const ScreenManager&) = delete;

    void start();
    void request_rebuild();
    void flush_requested_page();
    lv_obj_t* current_screen() const;
    screen::BaseScreen* current() const { return current_screen_.get(); }

    // Forwards a key to the current screen. Returns true when consumed.
    bool dispatch_key(uint32_t key);

private:
    std::unique_ptr<screen::BaseScreen> create_screen(model::AppPage page);
    void load_screen(std::unique_ptr<screen::BaseScreen> next_screen);

    viewmodel::BaseViewModel& view_model_;
    AssetManager& assets_;
    std::unique_ptr<screen::BaseScreen> current_screen_;
    lv_observer_t* nav_observer_ = nullptr;
    bool switch_scheduled_ = false;
};

}  // namespace app
