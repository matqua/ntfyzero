// SPDX-License-Identifier: MIT

#include "select_list.h"

#include "asset_manager.h"
#include "theme.h"
#include "ui_fonts.h"

#include <algorithm>

namespace view::widgets {
namespace {

// Child indices inside a row.
enum RowChild : uint32_t { kAccent = 0, kText = 1, kValue = 2, kBadge = 3 };

lv_color_t accent_color(AccentKind kind, const ThemePalette& c) {
    switch (kind) {
        case AccentKind::Primary: return c.primary;
        case AccentKind::Info: return c.info;
        case AccentKind::Warning: return c.warning;
        case AccentKind::Error: return c.error;
        case AccentKind::Disabled: return c.text_disabled;
        case AccentKind::None: break;
    }
    return c.surface;
}

}  // namespace

SelectList::SelectList(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent),
      view_model_(view_model),
      assets_(assets),
      restore_id_(view_model.nav().selection) {}

void SelectList::build() {
    if (core_obj_) {
        return;
    }
    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_flow(core_obj_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(core_obj_, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(core_obj_, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_pad_row(core_obj_, 0, 0);

    empty_label_ = lv_label_create(parent_);
    lv_obj_set_width(empty_label_, LV_PCT(90));
    lv_label_set_long_mode(empty_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(empty_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(empty_label_, ui_fonts(assets_).normal, 0);
    lv_obj_center(empty_label_);

    lv_subject_add_observer_obj(view_model_.dark_mode_subject(), theme_cb, core_obj_, this);
    rebuild();
}

void SelectList::set_empty_text(const std::string& text) {
    empty_text_ = text;
    if (empty_label_) {
        lv_label_set_text(empty_label_, empty_text_.c_str());
    }
}

void SelectList::set_value_width(int32_t width) {
    value_width_ = width;
    rebuild();
}

std::string SelectList::selected_id() const {
    if (selected_ < 0 || selected_ >= static_cast<int>(items_.size())) {
        return {};
    }
    return items_[static_cast<size_t>(selected_)].id;
}

void SelectList::set_items(std::vector<ListItem> items) {
    // The first rows restore the selection this page had before navigating away.
    const auto previous_id = selected_ < 0 && !restore_id_.empty() ? restore_id_ : selected_id();
    const int previous_index = selected_;
    items_ = std::move(items);
    if (!items_.empty()) {
        restore_id_.clear();
    }
    selected_ = -1;
    if (!previous_id.empty()) {
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].id == previous_id && !items_[i].header) {
                selected_ = static_cast<int>(i);
                break;
            }
        }
    }
    if (selected_ < 0 && !items_.empty()) {
        const int start = std::clamp(previous_index, 0, static_cast<int>(items_.size()) - 1);
        selected_ = items_[static_cast<size_t>(start)].header ? step(start, 1) : start;
    }
    rebuild();
}

void SelectList::rebuild() {
    if (!core_obj_) {
        return;
    }
    const auto& fonts = ui_fonts(assets_);
    lv_obj_clean(core_obj_);
    rows_.clear();
    rows_.reserve(items_.size());

    for (const auto& item : items_) {
        auto* row = lv_obj_create(core_obj_);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_ver(row, item.header ? 2 : 3, 0);
        lv_obj_set_style_pad_right(row, 5, 0);
        lv_obj_set_style_pad_column(row, 4, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);

        auto* accent = lv_obj_create(row);  // kAccent
        lv_obj_remove_style_all(accent);
        // Grows with the App settings text size: 1 px per step per text line.
        const int step = text_size();
        lv_obj_set_size(accent, 3, item.subtitle.empty() ? 16 + step : 30 + 2 * step);
        lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, 0);

        auto* text = lv_obj_create(row);  // kText
        lv_obj_remove_style_all(text);
        lv_obj_set_height(text, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(text, 1);
        lv_obj_set_flex_flow(text, LV_FLEX_FLOW_COLUMN);
        lv_obj_clear_flag(text, LV_OBJ_FLAG_SCROLLABLE);

        auto* title = lv_label_create(text);
        const auto title_text = item.icons.empty() ? item.title : item.icons + " " + item.title;
        lv_label_set_text(title, title_text.c_str());
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_set_width(title, LV_PCT(100));
        lv_obj_set_style_text_font(title, item.bold || item.header ? fonts.bold : fonts.normal, 0);

        if (!item.subtitle.empty()) {
            auto* subtitle = lv_label_create(text);
            lv_label_set_text(subtitle, item.subtitle.c_str());
            lv_label_set_long_mode(subtitle, LV_LABEL_LONG_DOT);
            lv_obj_set_width(subtitle, LV_PCT(100));
            lv_obj_set_style_text_font(subtitle, fonts.small, 0);
        }

        auto* value = lv_label_create(row);  // kValue
        lv_label_set_text(value, item.value.c_str());
        lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
        lv_obj_set_style_max_width(value, value_width_, 0);
        lv_obj_set_style_text_font(value, fonts.small, 0);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
        if (item.value.empty()) {
            lv_obj_add_flag(value, LV_OBJ_FLAG_HIDDEN);
        }

        auto* badge = lv_label_create(row);  // kBadge
        lv_label_set_text(badge, item.badge.c_str());
        lv_obj_set_style_text_font(badge, fonts.small, 0);
        lv_obj_set_style_radius(badge, 8, 0);
        lv_obj_set_style_pad_hor(badge, 5, 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        if (item.badge.empty()) {
            lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
        }
        rows_.push_back(row);
    }

    if (empty_label_) {
        lv_label_set_text(empty_label_, empty_text_.c_str());
        if (items_.empty()) {
            lv_obj_remove_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    apply_theme();
    apply_selection(true);
}

void SelectList::apply_theme() {
    if (!core_obj_) {
        return;
    }
    const auto c = palette(view_model_.is_dark_mode());
    if (empty_label_) {
        lv_obj_set_style_text_color(empty_label_, c.text_disabled, 0);
    }
    for (size_t i = 0; i < rows_.size(); ++i) {
        const auto& item = items_[i];
        auto* row = rows_[i];
        const bool selected = static_cast<int>(i) == selected_;
        lv_obj_set_style_bg_color(row, selected ? lv_color_mix(c.primary, c.surface, LV_OPA_30)
                                                : (item.header ? c.bar : c.surface), 0);
        auto* accent = lv_obj_get_child(row, kAccent);
        lv_obj_set_style_bg_color(accent, accent_color(item.accent, c), 0);
        lv_obj_set_style_bg_opa(accent, item.accent == AccentKind::None ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
        const auto text_color = item.dim || item.header ? c.text_disabled : c.text;
        lv_obj_set_style_text_color(lv_obj_get_child(row, kText), text_color, 0);
        auto* text = lv_obj_get_child(row, kText);
        if (lv_obj_get_child_count(text) > 1) {
            lv_obj_set_style_text_color(lv_obj_get_child(text, 1), c.text_disabled, 0);
            if (selected) {
                lv_obj_set_style_text_color(lv_obj_get_child(text, 1), c.text, 0);
            }
        }
        lv_obj_set_style_text_color(lv_obj_get_child(row, kValue),
                                    selected ? c.text : c.text_disabled, 0);
        auto* badge = lv_obj_get_child(row, kBadge);
        lv_obj_set_style_bg_color(badge, c.primary, 0);
        lv_obj_set_style_text_color(badge, c.surface, 0);
    }
}

int SelectList::step(int from, int delta) const {
    const int count = static_cast<int>(items_.size());
    int index = from;
    for (int guard = 0; guard < count; ++guard) {
        index += delta;
        if (index < 0 || index >= count) {
            return from;
        }
        if (!items_[static_cast<size_t>(index)].header) {
            return index;
        }
    }
    return from;
}

void SelectList::select_index(int index) {
    if (items_.empty()) {
        selected_ = -1;
        return;
    }
    selected_ = std::clamp(index, 0, static_cast<int>(items_.size()) - 1);
    if (items_[static_cast<size_t>(selected_)].header) {
        selected_ = step(selected_, 1);
    }
    apply_theme();
    apply_selection(true);
    view_model_.remember_selection(selected_id());
}

void SelectList::select_id(const std::string& id) {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].id == id) {
            select_index(static_cast<int>(i));
            return;
        }
    }
}

void SelectList::apply_selection(bool scroll) {
    if (!scroll || selected_ < 0 || selected_ >= static_cast<int>(rows_.size())) {
        return;
    }
    lv_obj_update_layout(core_obj_);
    // Keep a section header visible above the first selectable row.
    if (selected_ > 0 && items_[static_cast<size_t>(selected_ - 1)].header &&
        step(selected_, -1) == selected_) {
        lv_obj_scroll_to_y(core_obj_, 0, LV_ANIM_OFF);
        return;
    }
    lv_obj_scroll_to_view(rows_[static_cast<size_t>(selected_)], LV_ANIM_OFF);
}

bool SelectList::handle_key(uint32_t key) {
    if (items_.empty()) {
        return false;
    }
    int next = selected_;
    switch (key) {
        case LV_KEY_UP: next = step(selected_, -1); break;
        case LV_KEY_DOWN: next = step(selected_, 1); break;
        case LV_KEY_PREV:
            for (int i = 0; i < 4; ++i) next = step(next, -1);
            break;
        case LV_KEY_NEXT:
            for (int i = 0; i < 4; ++i) next = step(next, 1);
            break;
        case LV_KEY_HOME: next = step(-1, 1); break;
        case LV_KEY_END: next = step(static_cast<int>(items_.size()), -1); break;
        default: return false;
    }
    if (next != selected_ && next >= 0) {
        selected_ = next;
        apply_theme();
        apply_selection(true);
        view_model_.remember_selection(selected_id());
    }
    return true;
}

void SelectList::theme_cb(lv_observer_t* observer, lv_subject_t*) {
    if (auto* list = static_cast<SelectList*>(lv_observer_get_user_data(observer))) {
        list->apply_theme();
    }
}

}  // namespace view::widgets
