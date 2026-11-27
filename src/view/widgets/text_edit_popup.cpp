// SPDX-License-Identifier: MIT

#include "text_edit_popup.h"

#include "asset_manager.h"
#include "theme.h"
#include "ui_fonts.h"

namespace view::widgets {
namespace {

TextEditPopup* g_instance = nullptr;

// Keypad keys carry UTF-8 bytes packed little-endian into a uint32.
std::string key_to_utf8(uint32_t key) {
    std::string out;
    for (int i = 0; i < 4; ++i) {
        const auto byte = static_cast<char>((key >> (8 * i)) & 0xFFU);
        if (byte == 0) {
            break;
        }
        out += byte;
    }
    return out;
}

}  // namespace

TextEditPopup* TextEditPopup::instance() {
    return g_instance;
}

void TextEditPopup::set_instance(TextEditPopup* popup) {
    g_instance = popup;
}

TextEditPopup::TextEditPopup(lv_obj_t* parent,
                             viewmodel::BaseViewModel& view_model,
                             app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void TextEditPopup::build() {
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
    lv_obj_set_size(panel_, 300, LV_SIZE_CONTENT);
    lv_obj_align(panel_, LV_ALIGN_TOP_MID, 0, 6);
    lv_obj_set_style_radius(panel_, 6, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);
    lv_obj_set_style_pad_all(panel_, 8, 0);
    lv_obj_set_style_pad_row(panel_, 5, 0);
    lv_obj_set_flex_flow(panel_, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);

    title_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(title_, fonts.bold, 0);
    lv_obj_set_width(title_, LV_PCT(100));
    lv_label_set_long_mode(title_, LV_LABEL_LONG_DOT);

    textarea_ = lv_textarea_create(panel_);
    lv_obj_set_width(textarea_, LV_PCT(100));
    lv_obj_set_style_text_font(textarea_, fonts.normal, 0);
    lv_obj_set_style_pad_all(textarea_, 4, 0);
    lv_obj_set_style_radius(textarea_, 4, 0);
    // Keys are delivered by handle_key(); the textarea is never in an input group.
    lv_obj_add_state(textarea_, LV_STATE_FOCUSED);

    hint_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(hint_, fonts.small, 0);
    lv_obj_set_width(hint_, LV_PCT(100));
    lv_label_set_long_mode(hint_, LV_LABEL_LONG_WRAP);

    lv_subject_add_observer_obj(view_model_.dark_mode_subject(), theme_cb, core_obj_, this);
    lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void TextEditPopup::open(const TextEditOptions& options, DoneFn on_done) {
    if (!core_obj_) {
        build();
    }
    options_ = options;
    on_done_ = std::move(on_done);
    // Follow the current App settings text size (the popup is built once).
    const auto& fonts = ui_fonts(assets_);
    lv_obj_set_style_text_font(title_, fonts.bold, 0);
    lv_obj_set_style_text_font(textarea_, fonts.normal, 0);
    lv_obj_set_style_text_font(hint_, fonts.small, 0);
    lv_label_set_text(title_, options_.title.c_str());
    lv_textarea_set_one_line(textarea_, !options_.multiline);
    if (options_.multiline) {
        lv_obj_set_height(textarea_, 62);
    } else {
        lv_obj_set_height(textarea_, LV_SIZE_CONTENT);
    }
    lv_textarea_set_password_mode(textarea_, options_.password);
    lv_textarea_set_max_length(textarea_, static_cast<uint32_t>(options_.max_length));
    lv_textarea_set_text(textarea_, options_.initial.c_str());
    lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST);
    std::string hint = options_.hint;
    if (!hint.empty()) {
        hint += "\n";
    }
    hint += options_.multiline ? "TAB save   ENTER new line   ESC cancel"
                               : "ENTER save   ESC cancel";
    lv_label_set_text(hint_, hint.c_str());
    apply_theme();
    lv_obj_move_foreground(core_obj_);
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void TextEditPopup::close() {
    if (core_obj_) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
    on_done_ = nullptr;
}

bool TextEditPopup::visible() const {
    return core_obj_ && !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void TextEditPopup::finish(bool accept) {
    auto done = std::move(on_done_);
    const std::string text = lv_textarea_get_text(textarea_);
    close();
    if (accept && done) {
        done(text);
    }
}

bool TextEditPopup::handle_key(uint32_t key) {
    if (!visible()) {
        return false;
    }
    switch (key) {
        case LV_KEY_ESC:
            finish(false);
            return true;
        case LV_KEY_ENTER:
            if (options_.multiline) {
                lv_textarea_add_char(textarea_, '\n');
            } else {
                finish(true);
            }
            return true;
        case LV_KEY_NEXT:  // Tab
            finish(true);
            return true;
        case LV_KEY_BACKSPACE:
            lv_textarea_delete_char(textarea_);
            return true;
        case LV_KEY_DEL:
            lv_textarea_delete_char_forward(textarea_);
            return true;
        case LV_KEY_LEFT:
            lv_textarea_cursor_left(textarea_);
            return true;
        case LV_KEY_RIGHT:
            lv_textarea_cursor_right(textarea_);
            return true;
        case LV_KEY_UP:
            lv_textarea_cursor_up(textarea_);
            return true;
        case LV_KEY_DOWN:
            lv_textarea_cursor_down(textarea_);
            return true;
        case LV_KEY_HOME:
            lv_textarea_set_cursor_pos(textarea_, 0);
            return true;
        case LV_KEY_END:
            lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST);
            return true;
        default:
            break;
    }
    if (key >= 0x20 && key != 0x7F) {
        const auto text = key_to_utf8(key);
        if (!text.empty()) {
            lv_textarea_add_text(textarea_, text.c_str());
        }
    }
    return true;  // swallow everything else while open
}

void TextEditPopup::apply_theme() {
    if (!panel_) {
        return;
    }
    const auto c = palette(view_model_.is_dark_mode());
    lv_obj_set_style_bg_color(panel_, c.surface, 0);
    lv_obj_set_style_border_color(panel_, c.border, 0);
    lv_obj_set_style_text_color(title_, c.text, 0);
    lv_obj_set_style_text_color(hint_, c.text_disabled, 0);
    lv_obj_set_style_bg_color(textarea_, c.background, 0);
    lv_obj_set_style_text_color(textarea_, c.text, 0);
    lv_obj_set_style_border_color(textarea_, c.primary, 0);
    lv_obj_set_style_border_width(textarea_, 1, 0);
    lv_obj_set_style_border_color(textarea_, c.primary, LV_PART_CURSOR | LV_STATE_FOCUSED);
}

void TextEditPopup::theme_cb(lv_observer_t* observer, lv_subject_t*) {
    if (auto* popup = static_cast<TextEditPopup*>(lv_observer_get_user_data(observer))) {
        popup->apply_theme();
    }
}

}  // namespace view::widgets
