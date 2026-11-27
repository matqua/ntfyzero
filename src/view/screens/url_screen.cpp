// SPDX-License-Identifier: MIT

#include "url_screen.h"

#include "qr_view.h"
#include "theme.h"
#include "ui_fonts.h"

namespace screen {
namespace {

constexpr int kPad = 4;
constexpr int kBorder = 3;
constexpr int kInlineQr = view::kContentHeight - 2 * kPad - 2 * kBorder;
constexpr int kZoomQr = view::kScreenHeight - 2 * kBorder;

bool is_web_url(const std::string& text) {
    return text.rfind("http://", 0) == 0 || text.rfind("https://", 0) == 0;
}

lv_obj_t* add_label(lv_obj_t* parent, const std::string& text, const lv_font_t* font,
                    lv_color_t color) {
    auto* label = lv_label_create(parent);
    lv_label_set_text(label, text.c_str());
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    return label;
}

}  // namespace

UrlScreen::UrlScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets),
      text_(view_model.nav().text),
      caption_(view_model.nav().label) {
    init();
}

UrlScreen::~UrlScreen() {
    if (zoom_) {
        lv_obj_delete(zoom_);
    }
}

void UrlScreen::build_content(lv_obj_t* content) {
    set_title(caption_.empty() ? "Link" : caption_);
    const auto& fonts = view::ui_fonts(assets());
    const auto c = view::palette(view_model().is_dark_mode());

    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(content, kPad, 0);
    lv_obj_set_style_pad_column(content, 6, 0);

    const int inline_scale = view::widgets::qr_scale(text_, kInlineQr);
    const int zoom_scale = view::widgets::qr_scale(text_, kZoomQr);
    can_zoom_ = zoom_scale > 0 && !text_.empty();
    lv_obj_t* qr = nullptr;
    if (!text_.empty() && inline_scale > 0) {
        qr = view::widgets::create_qr(content, text_, kInlineQr, kBorder);
    }
    if (!qr) {
        auto* box = lv_obj_create(content);
        lv_obj_remove_style_all(box);
        lv_obj_set_size(box, kInlineQr, kInlineQr);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
        auto* note = lv_label_create(box);
        lv_label_set_text(note, text_.empty()       ? "Nothing to encode"
                                : can_zoom_          ? "Press ENTER for the QR code"
                                                     : "Too long for a QR code");
        lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(note, LV_PCT(100));
        lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(note, fonts.small, 0);
        lv_obj_set_style_text_color(note, c.text_disabled, 0);
        lv_obj_center(note);
    }

    scroll_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroll_);
    lv_obj_set_height(scroll_, LV_PCT(100));
    lv_obj_set_flex_grow(scroll_, 1);
    lv_obj_set_flex_flow(scroll_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(scroll_, 3, 0);
    lv_obj_set_scroll_dir(scroll_, LV_DIR_VER);

    const bool web = is_web_url(text_);
    add_label(scroll_, web ? "Scan to open on a phone" : "Scan to copy on a phone", fonts.small,
              c.text_disabled);
    add_label(scroll_, text_.empty() ? "(empty)" : text_, fonts.normal, web ? c.info : c.text);
    if (inline_scale == 1 && can_zoom_) {
        add_label(scroll_, "Dense code: press ENTER to enlarge", fonts.small, c.text_disabled);
    }

    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {"Zoom", [this] { toggle_zoom(); }, can_zoom_},
        {},
        {},
        {},
    }});
}

void UrlScreen::toggle_zoom() {
    if (zoom_) {
        lv_obj_delete(zoom_);
        zoom_ = nullptr;
        return;
    }
    if (!can_zoom_) {
        return;
    }
    zoom_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(zoom_);
    lv_obj_set_size(zoom_, view::kScreenWidth, view::kScreenHeight);
    lv_obj_set_style_bg_color(zoom_, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(zoom_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(zoom_, LV_OBJ_FLAG_SCROLLABLE);
    if (auto* qr = view::widgets::create_qr(zoom_, text_, kZoomQr, kBorder)) {
        lv_obj_center(qr);
    }
}

bool UrlScreen::on_key(uint32_t key) {
    if (zoom_) {
        toggle_zoom();  // any key closes the enlarged code
        return true;
    }
    switch (key) {
        case LV_KEY_UP:
            lv_obj_scroll_by_bounded(scroll_, 0, 36, LV_ANIM_OFF);
            return true;
        case LV_KEY_DOWN:
            lv_obj_scroll_by_bounded(scroll_, 0, -36, LV_ANIM_OFF);
            return true;
        case LV_KEY_ENTER:
            toggle_zoom();
            return true;
        case LV_KEY_LEFT:
            view_model().back();
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

std::vector<view::widgets::HelpRow> UrlScreen::help_rows() const {
    return {
        {"F/X", "Scroll the text"},
        {"5 / ENTER", "Full-screen QR code (any key closes)"},
        {"4 / ESC", "Back"},
        {"", "No browser or clipboard: scan the code with a phone"},
    };
}

}  // namespace screen
