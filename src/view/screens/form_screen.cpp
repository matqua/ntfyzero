// SPDX-License-Identifier: MIT

#include "form_screen.h"

namespace screen {

int cycle_index(int index, int delta, int count) {
    if (count <= 0) {
        return 0;
    }
    return ((index + delta) % count + count) % count;
}

FormScreen::FormScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {}

void FormScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectList>(content, view_model(), assets());
    list_->build();
    list_->set_value_width(value_width_);
    build_form();
}

void FormScreen::refresh() {
    if (!list_) {
        return;
    }
    rows_ = rows();
    std::vector<view::widgets::ListItem> items;
    items.reserve(rows_.size());
    for (const auto& row : rows_) {
        view::widgets::ListItem item;
        item.id = row.id;
        item.title = row.title;
        item.value = row.cycle && !row.header ? choice(row.value) : row.value;
        item.header = row.header;
        item.dim = row.dim;
        items.push_back(std::move(item));
    }
    list_->set_items(std::move(items));
    if (!pending_selection_.empty()) {
        list_->select_id(pending_selection_);
        pending_selection_.clear();
    }
}

void FormScreen::select_row(const std::string& id) {
    if (list_ && !list_->empty()) {
        list_->select_id(id);
    } else {
        pending_selection_ = id;
    }
}

void FormScreen::set_empty_text(const std::string& text) {
    if (list_) {
        list_->set_empty_text(text);
    }
}

void FormScreen::changed() {
    commit();
    refresh();
}

bool FormScreen::on_key(uint32_t key) {
    if (list_->handle_key(key)) {
        return true;
    }
    const auto id = list_->selected_id();
    const FormRow* row = nullptr;
    for (const auto& r : rows_) {
        if (r.id == id) {
            row = &r;
        }
    }
    switch (key) {
        case LV_KEY_LEFT:
        case LV_KEY_RIGHT:
            if (row && row->cycle) {
                const auto cycle = row->cycle;  // rows_ is rebuilt by changed()
                cycle(key == LV_KEY_LEFT ? -1 : 1);
                changed();
            }
            return true;
        case LV_KEY_ENTER:
            if (row && row->activate) {
                const auto activate = row->activate;
                activate();
                refresh();
            } else if (row && row->cycle) {
                const auto cycle = row->cycle;
                cycle(1);
                changed();
            }
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

}  // namespace screen
