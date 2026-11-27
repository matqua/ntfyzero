// SPDX-License-Identifier: MIT
// Base for settings pages: a SelectList of rows. Left/right cycle a row's value, ENTER runs its
// action (or cycles forward when it has none). Rows are rebuilt after every change, so a row
// can appear or disappear depending on other values.

#pragma once

#include "base_screen.h"
#include "select_list.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace screen {

struct FormRow {
    std::string id;
    std::string title;
    std::string value;
    std::function<void(int delta)> cycle;  // left/right; null when the row has no choices
    std::function<void()> activate;        // ENTER; null: cycle(+1)
    bool header{false};
    bool dim{false};
};

class FormScreen : public BaseScreen {
public:
    FormScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;

    // Common row values.
    static std::string on_off(bool value) { return value ? "On" : "Off"; }
    static std::string choice(const std::string& value) { return "< " + value + " >"; }

protected:
    void build_content(lv_obj_t* content) override;
    void on_data_changed() override { refresh(); }

    // Called once from build_content: set the title and nav bar here.
    virtual void build_form() = 0;
    virtual std::vector<FormRow> rows() = 0;
    // Called after a row changed a value: persist it.
    virtual void commit() {}

    void refresh();
    // Commits and refreshes; for values changed asynchronously (text editor callbacks).
    void changed();
    void set_value_width(int32_t width) { value_width_ = width; }
    std::string selected_id() const { return list_ ? list_->selected_id() : std::string(); }
    // Selects a row now, or after the first refresh when called from build_form().
    void select_row(const std::string& id);
    void set_empty_text(const std::string& text);

private:
    std::unique_ptr<view::widgets::SelectList> list_;
    std::vector<FormRow> rows_;
    int32_t value_width_{130};
    std::string pending_selection_;
};

// Cycles index within [0, count) by delta, wrapping.
int cycle_index(int index, int delta, int count);

}  // namespace screen
