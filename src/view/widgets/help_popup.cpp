/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "help_popup.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "theme.h"
#include "ui_fonts.h"

namespace view::widgets {

HelpPopup::HelpPopup(lv_obj_t* parent,
                     viewmodel::BaseViewModel& view_model,
                     app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void HelpPopup::build() {
    if (core_obj_ || !parent_) {
        return;
    }
    const auto& fonts = ui_fonts(assets_);

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_50, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);

    panel_ = lv_obj_create(core_obj_);
    lv_obj_remove_style_all(panel_);
    lv_obj_set_size(panel_, 304, 158);
    lv_obj_center(panel_);
    lv_obj_set_style_radius(panel_, 6, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);

    title_ = lv_label_create(panel_);
    lv_label_set_text(title_, "Keyboard help");
    lv_obj_set_style_text_font(title_, fonts.bold, 0);
    lv_obj_align(title_, LV_ALIGN_TOP_LEFT, 10, 6);

    page_badge_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(page_badge_, fonts.small, 0);
    lv_obj_set_style_radius(page_badge_, 3, 0);
    lv_obj_set_style_pad_hor(page_badge_, 6, 0);
    lv_obj_set_style_pad_ver(page_badge_, 1, 0);
    lv_obj_set_style_bg_opa(page_badge_, LV_OPA_20, 0);
    lv_obj_align(page_badge_, LV_ALIGN_TOP_RIGHT, -8, 6);

    rows_ = lv_obj_create(panel_);
    lv_obj_remove_style_all(rows_);
    lv_obj_set_size(rows_, 288, 112);
    lv_obj_align(rows_, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_set_flex_flow(rows_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(rows_, 1, 0);
    lv_obj_set_scroll_dir(rows_, LV_DIR_VER);

    footer_ = lv_label_create(panel_);
    lv_label_set_text(footer_, "fn+H / ESC close   F/X scroll");
    lv_obj_set_style_text_font(footer_, fonts.small, 0);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_LEFT, 10, -4);

    lv_subject_add_observer_obj(view_model_.dark_mode_subject(), theme_observer_cb, core_obj_, this);
    hide();
}

void HelpPopup::show(const std::string& page_name, const std::vector<HelpRow>& rows) {
    if (!core_obj_) {
        build();
    }
    const auto& fonts = ui_fonts(assets_);
    lv_label_set_text(page_badge_, page_name.c_str());
    lv_obj_clean(rows_);
    labels_.clear();
    for (const auto& row : rows) {
        auto* line = lv_obj_create(rows_);
        lv_obj_remove_style_all(line);
        lv_obj_set_size(line, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);

        auto* key = lv_label_create(line);
        lv_label_set_text(key, row.key.c_str());
        lv_obj_set_width(key, 96);
        lv_obj_set_style_text_font(key, fonts.bold, 0);
        lv_obj_align(key, LV_ALIGN_TOP_LEFT, 0, 0);

        auto* action = lv_label_create(line);
        lv_label_set_text(action, row.action.c_str());
        lv_label_set_long_mode(action, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(action, 186);
        lv_obj_set_style_text_font(action, fonts.small, 0);
        lv_obj_align(action, LV_ALIGN_TOP_RIGHT, 0, 1);
        labels_.emplace_back(key, action);
    }
    lv_obj_scroll_to_y(rows_, 0, LV_ANIM_OFF);
    apply_theme();
    lv_obj_move_foreground(core_obj_);
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void HelpPopup::hide() {
    if (core_obj_ && lv_obj_is_valid(core_obj_)) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool HelpPopup::visible() const {
    return core_obj_ && lv_obj_is_valid(core_obj_) &&
           !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

bool HelpPopup::handle_key(uint32_t key) {
    if (!visible()) {
        return false;
    }
    if (key == LV_KEY_UP) {
        lv_obj_scroll_by_bounded(rows_, 0, 32, LV_ANIM_OFF);
    } else if (key == LV_KEY_DOWN) {
        lv_obj_scroll_by_bounded(rows_, 0, -32, LV_ANIM_OFF);
    } else if (key == LV_KEY_ESC || key == LV_KEY_ENTER) {
        hide();
    }
    return true;
}

void HelpPopup::apply_theme() {
    if (!panel_) {
        return;
    }
    const auto colors = view::palette(view_model_.is_dark_mode());
    lv_obj_set_style_bg_color(panel_, colors.surface, 0);
    lv_obj_set_style_border_color(panel_, colors.border, 0);
    lv_obj_set_style_text_color(title_, colors.text, 0);
    lv_obj_set_style_bg_color(page_badge_, colors.primary, 0);
    lv_obj_set_style_text_color(page_badge_, colors.primary, 0);
    lv_obj_set_style_text_color(footer_, colors.text_disabled, 0);
    for (auto& [key, action] : labels_) {
        lv_obj_set_style_text_color(key, colors.primary, 0);
        lv_obj_set_style_text_color(action, colors.text, 0);
    }
}

void HelpPopup::theme_observer_cb(lv_observer_t* observer, lv_subject_t*) {
    if (auto* popup = static_cast<HelpPopup*>(lv_observer_get_user_data(observer))) {
        popup->apply_theme();
    }
}

}  // namespace view::widgets
