/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "navbar.h"

#include "asset_manager.h"
#include "bindings.h"
#include "linux_input.h"
#include "theme.h"
#include "ui_fonts.h"

namespace view::widgets {

NavBar::NavBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

NavBar::~NavBar() {
    for (size_t i = 0; i < slots_.size(); ++i) {
        if (slots_[i].button) {
            platform::unregister_nav_button(i, slots_[i].button);
        }
    }
}

void NavBar::build() {
    if (core_obj_) {
        return;
    }
    const auto& fonts = default_ui_fonts(assets_);

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), kNavBarHeight);
    lv_obj_align(core_obj_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(core_obj_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(core_obj_, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    reactive::bind_theme(core_obj_, view_model_.dark_mode_subject(), reactive::ThemeRole::Bar);

    for (size_t i = 0; i < slots_.size(); ++i) {
        auto& slot = slots_[i];
        slot.button = lv_obj_create(core_obj_);
        lv_obj_remove_style_all(slot.button);
        lv_obj_set_size(slot.button, kScreenWidth / 5, LV_PCT(100));
        lv_obj_clear_flag(slot.button, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(slot.button, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_flex_flow(slot.button, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(slot.button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(slot.button, 3, 0);
        lv_obj_add_event_cb(slot.button, clicked_cb, LV_EVENT_CLICKED, this);

        slot.key = lv_label_create(slot.button);
        lv_label_set_text_fmt(slot.key, "%d", static_cast<int>(i + 4));
        lv_obj_set_style_text_font(slot.key, fonts.bold, 0);

        slot.label = lv_label_create(slot.button);
        lv_label_set_text(slot.label, "");
        lv_label_set_long_mode(slot.label, LV_LABEL_LONG_CLIP);
        lv_obj_set_style_max_width(slot.label, kScreenWidth / 5 - 14, 0);
        lv_obj_set_style_text_font(slot.label, fonts.small, 0);

        platform::register_nav_button(i, slot.button);
    }
    platform::set_nav_shortcut_mode(false);
    lv_subject_add_observer_obj(view_model_.dark_mode_subject(), theme_cb, core_obj_, this);
    refresh();
}

void NavBar::set_actions(NavActions actions) {
    actions_ = std::move(actions);
    refresh();
}

void NavBar::set_label(size_t index, const std::string& label) {
    if (index < actions_.size()) {
        actions_[index].label = label;
        refresh();
    }
}

void NavBar::set_enabled(size_t index, bool enabled) {
    if (index < actions_.size()) {
        actions_[index].enabled = enabled;
        refresh();
    }
}

void NavBar::refresh() {
    if (!core_obj_) {
        return;
    }
    for (size_t i = 0; i < slots_.size(); ++i) {
        const auto& action = actions_[i];
        auto& slot = slots_[i];
        const bool used = !action.label.empty();
        lv_label_set_text(slot.label, action.label.c_str());
        if (used) {
            lv_obj_remove_flag(slot.key, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(slot.key, LV_OBJ_FLAG_HIDDEN);
        }
        if (used && action.enabled && action.on_press) {
            lv_obj_add_flag(slot.button, LV_OBJ_FLAG_CLICKABLE);
        } else {
            lv_obj_clear_flag(slot.button, LV_OBJ_FLAG_CLICKABLE);
        }
    }
    apply_theme();
}

void NavBar::apply_theme() {
    const auto colors = palette(view_model_.is_dark_mode());
    for (size_t i = 0; i < slots_.size(); ++i) {
        const bool active = actions_[i].enabled && actions_[i].on_press;
        lv_obj_set_style_text_color(slots_[i].key, active ? colors.primary : colors.text_disabled, 0);
        lv_obj_set_style_text_color(slots_[i].label, active ? colors.text : colors.text_disabled, 0);
    }
}

void NavBar::clicked_cb(lv_event_t* event) {
    auto* bar = static_cast<NavBar*>(lv_event_get_user_data(event));
    auto* target = static_cast<lv_obj_t*>(lv_event_get_current_target(event));
    if (!bar) {
        return;
    }
    for (size_t i = 0; i < bar->slots_.size(); ++i) {
        if (bar->slots_[i].button == target) {
            // Copy: the action may replace the bar's actions.
            const auto action = bar->actions_[i].on_press;
            if (action && bar->actions_[i].enabled) {
                action();
            }
            return;
        }
    }
}

void NavBar::theme_cb(lv_observer_t* observer, lv_subject_t*) {
    if (auto* bar = static_cast<NavBar*>(lv_observer_get_user_data(observer))) {
        bar->apply_theme();
    }
}

}  // namespace view::widgets
