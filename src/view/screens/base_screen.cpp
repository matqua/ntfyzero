/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_screen.h"

#include "asset_manager.h"
#include "bindings.h"
#include "theme.h"

namespace screen {

BaseScreen::BaseScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : view_model_(view_model), assets_(assets) {}

BaseScreen::~BaseScreen() {
    alive_.reset();
    title_bar_.reset();
    nav_bar_.reset();

    if (root_ && lv_obj_is_valid(root_)) {
        lv_obj_delete(root_);
    }
}

void BaseScreen::init() {
    if (root_) {
        return;
    }

    root_ = lv_obj_create(nullptr);
    lv_obj_remove_style_all(root_);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_set_size(root_, view::kScreenWidth, view::kScreenHeight);
    reactive::bind_theme(root_, view_model_.dark_mode_subject(), reactive::ThemeRole::Screen);

    title_bar_ = std::make_unique<view::widgets::TitleBar>(root_, view_model_, assets_);
    title_bar_->build();

    nav_bar_ = std::make_unique<view::widgets::NavBar>(root_, view_model_, assets_);
    nav_bar_->build();

    content_ = lv_obj_create(root_);
    lv_obj_remove_style_all(content_);
    lv_obj_set_size(content_, LV_PCT(100), view::kContentHeight);
    lv_obj_align(content_, LV_ALIGN_TOP_MID, 0, view::kTitleBarHeight);
    lv_obj_clear_flag(content_, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(content_, view_model_.dark_mode_subject(), reactive::ThemeRole::Surface);

    build_content(content_);
    // Fires immediately once, then on every data change.
    lv_subject_add_observer_obj(view_model_.data_version_subject(), data_changed_cb, content_, this);
}

lv_obj_t* BaseScreen::root() const {
    return root_;
}

bool BaseScreen::on_key(uint32_t key) {
    if (key == LV_KEY_ESC) {
        view_model_.back();
        return true;
    }
    return false;
}

std::vector<view::widgets::HelpRow> BaseScreen::help_rows() const {
    auto rows = nav_help_rows();
    rows.push_back({"ESC", "Back"});
    return rows;
}

std::vector<view::widgets::HelpRow> BaseScreen::nav_help_rows() const {
    std::vector<view::widgets::HelpRow> rows;
    for (size_t i = 0; i < nav_actions_.size(); ++i) {
        if (!nav_actions_[i].label.empty()) {
            rows.push_back({std::to_string(i + 4), nav_actions_[i].label});
        }
    }
    return rows;
}

viewmodel::BaseViewModel& BaseScreen::view_model() {
    return view_model_;
}

app::AssetManager& BaseScreen::assets() {
    return assets_;
}

void BaseScreen::set_title(const std::string& title) {
    view_model_.set_title(title);
}

void BaseScreen::set_nav(view::widgets::NavActions actions) {
    nav_actions_ = actions;
    nav_bar_->set_actions(std::move(actions));
}

void BaseScreen::data_changed_cb(lv_observer_t* observer, lv_subject_t*) {
    if (auto* screen = static_cast<BaseScreen*>(lv_observer_get_user_data(observer))) {
        screen->on_data_changed();
    }
}

}  // namespace screen
