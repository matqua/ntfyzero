// SPDX-License-Identifier: MIT

#include "alert_banner.h"

#include "asset_manager.h"
#include "icons.h"
#include "theme.h"
#include "ui_fonts.h"
#include "ui_format.h"

namespace view::widgets {
namespace {

constexpr int32_t kWidth = 308;
constexpr int32_t kHeight = 58;
constexpr uint32_t kFlashStepMs = 140;
constexpr int kFlashBlinks = 3;

}  // namespace

AlertBanner::AlertBanner(lv_obj_t* parent,
                         viewmodel::BaseViewModel& view_model,
                         app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

AlertBanner::~AlertBanner() {
    if (hide_timer_) {
        lv_timer_delete(hide_timer_);
    }
    if (flash_timer_) {
        lv_timer_delete(flash_timer_);
    }
    if (flash_ && lv_obj_is_valid(flash_)) {
        lv_obj_delete(flash_);
    }
}

void AlertBanner::build() {
    if (core_obj_ || !parent_) {
        return;
    }
    const auto& fonts = default_ui_fonts(assets_);

    // The flash sits below the banner.
    flash_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(flash_);
    lv_obj_set_size(flash_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(flash_, LV_OPA_80, 0);
    lv_obj_clear_flag(flash_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(flash_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(flash_, LV_OBJ_FLAG_HIDDEN);

    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, kWidth, kHeight);
    lv_obj_align(core_obj_, LV_ALIGN_TOP_MID, 0, 3);
    lv_obj_set_style_radius(core_obj_, 6, 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(core_obj_, 1, 0);
    lv_obj_set_style_shadow_width(core_obj_, 10, 0);
    lv_obj_set_style_shadow_opa(core_obj_, LV_OPA_30, 0);
    lv_obj_set_style_clip_corner(core_obj_, true, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_CLICKABLE);

    accent_ = lv_obj_create(core_obj_);
    lv_obj_remove_style_all(accent_);
    lv_obj_set_size(accent_, 5, LV_PCT(100));
    lv_obj_set_style_bg_opa(accent_, LV_OPA_COVER, 0);
    lv_obj_align(accent_, LV_ALIGN_LEFT_MID, 0, 0);

    title_ = lv_label_create(core_obj_);
    lv_obj_set_width(title_, kWidth - 20);
    lv_label_set_long_mode(title_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(title_, fonts.bold, 0);
    lv_obj_align(title_, LV_ALIGN_TOP_LEFT, 12, 3);

    body_ = lv_label_create(core_obj_);
    lv_obj_set_width(body_, kWidth - 20);
    lv_label_set_long_mode(body_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(body_, fonts.normal, 0);
    lv_obj_align(body_, LV_ALIGN_TOP_LEFT, 12, 21);

    footer_ = lv_label_create(core_obj_);
    lv_obj_set_width(footer_, kWidth - 20);
    lv_label_set_long_mode(footer_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(footer_, fonts.small, 0);
    lv_obj_align(footer_, LV_ALIGN_TOP_LEFT, 12, 40);

    lv_subject_add_observer_obj(view_model_.dark_mode_subject(), theme_cb, core_obj_, this);
    apply_theme();
    hide();
}

void AlertBanner::show(const AlertBannerContent& content, uint32_t duration_ms) {
    if (!core_obj_) {
        build();
    }
    content_ = content;
    std::string title = std::string(icon::kBellRinging) + " ";
    if (!content.tag_icons.empty()) {
        title += content.tag_icons + " ";
    }
    title += single_line(content.title);
    lv_label_set_text(title_, title.c_str());
    lv_label_set_text(body_, single_line(content.body.empty() ? " " : content.body).c_str());

    std::string footer = content.topic_label;
    if (content.priority != 3) {
        footer += std::string("  ") + priority_name(content.priority);
    }
    if (content.more > 0) {
        footer += "  +" + std::to_string(content.more) + " more";
    }
    footer += content.topic_key.empty() ? "   ESC close" : "   ENTER open  ESC close";
    lv_label_set_text(footer_, footer.c_str());

    apply_theme();
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);

    if (duration_ms == 0) {  // stays until hidden
        if (hide_timer_) {
            lv_timer_pause(hide_timer_);
        }
        return;
    }
    if (!hide_timer_) {
        hide_timer_ = lv_timer_create(hide_timer_cb, duration_ms, this);
        lv_timer_set_auto_delete(hide_timer_, false);
    }
    lv_timer_set_period(hide_timer_, duration_ms);
    lv_timer_set_repeat_count(hide_timer_, 1);
    lv_timer_reset(hide_timer_);
    lv_timer_resume(hide_timer_);
}

void AlertBanner::hide() {
    if (hide_timer_) {
        lv_timer_pause(hide_timer_);
    }
    if (core_obj_) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool AlertBanner::visible() const {
    return core_obj_ && !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void AlertBanner::flash(int priority) {
    if (!flash_) {
        build();
    }
    flash_priority_ = priority;
    flash_steps_ = kFlashBlinks * 2;
    apply_theme();
    lv_obj_remove_flag(flash_, LV_OBJ_FLAG_HIDDEN);
    if (!flash_timer_) {
        flash_timer_ = lv_timer_create(flash_timer_cb, kFlashStepMs, this);
    }
    lv_timer_reset(flash_timer_);
    lv_timer_resume(flash_timer_);
}

void AlertBanner::stop_flash() {
    flash_steps_ = 0;
    if (flash_timer_) {
        lv_timer_pause(flash_timer_);
    }
    if (flash_) {
        lv_obj_add_flag(flash_, LV_OBJ_FLAG_HIDDEN);
    }
}

void AlertBanner::flash_timer_cb(lv_timer_t* timer) {
    auto* self = static_cast<AlertBanner*>(lv_timer_get_user_data(timer));
    if (!self) {
        return;
    }
    if (--self->flash_steps_ <= 0) {
        self->stop_flash();
        return;
    }
    // Odd steps show the overlay, even steps hide it.
    if (self->flash_steps_ % 2 == 0) {
        lv_obj_remove_flag(self->flash_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(self->flash_, LV_OBJ_FLAG_HIDDEN);
    }
}

void AlertBanner::hide_timer_cb(lv_timer_t* timer) {
    if (auto* self = static_cast<AlertBanner*>(lv_timer_get_user_data(timer))) {
        self->hide();
    }
}

void AlertBanner::apply_theme() {
    if (!core_obj_) {
        return;
    }
    const auto colors = palette(view_model_.is_dark_mode());
    const auto accent = priority_color(content_.priority, colors);
    lv_obj_set_style_bg_color(core_obj_, colors.surface, 0);
    lv_obj_set_style_border_color(core_obj_, accent, 0);
    lv_obj_set_style_shadow_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_color(accent_, accent, 0);
    lv_obj_set_style_text_color(title_, colors.text, 0);
    lv_obj_set_style_text_color(body_, colors.text, 0);
    lv_obj_set_style_text_color(footer_, colors.text_disabled, 0);
    if (flash_) {
        lv_obj_set_style_bg_color(flash_, priority_color(flash_priority_, colors), 0);
    }
}

void AlertBanner::theme_cb(lv_observer_t* observer, lv_subject_t*) {
    if (auto* self = static_cast<AlertBanner*>(lv_observer_get_user_data(observer))) {
        self->apply_theme();
    }
}

}  // namespace view::widgets
