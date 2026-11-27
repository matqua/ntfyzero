// SPDX-License-Identifier: MIT
// Keyboard-driven list: one selected row, up/down navigation, scrolls the selection into view.
// Used for topic and message lists and for settings forms (label on the left, value on the right).

#pragma once

#include "base_viewmodel.h"
#include "base_widget.h"

#include <cstdint>
#include <string>
#include <vector>

namespace app {
class AssetManager;
}

namespace view::widgets {

enum class AccentKind { None, Primary, Info, Warning, Error, Disabled };

struct ListItem {
    std::string id;
    std::string title;
    std::string subtitle;  // optional second line
    std::string value;     // right-aligned text (time, setting value)
    std::string badge;     // right-aligned pill (unread count); shown after value
    std::string icons;     // icon glyphs before the title
    AccentKind accent{AccentKind::None};  // left colour bar
    bool bold{false};
    bool dim{false};
    bool header{false};    // section header: not selectable
};

class SelectList : public BaseWidgets {
public:
    SelectList(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;

    // Replaces the rows. Keeps the selection on the same ID when it still exists. The page's
    // selection is remembered in its navigation entry and restored when the user comes back.
    void set_items(std::vector<ListItem> items);
    void set_empty_text(const std::string& text);
    void set_value_width(int32_t width);  // width of the right column (default 80)

    const std::vector<ListItem>& items() const { return items_; }
    int selected_index() const { return selected_; }
    std::string selected_id() const;
    void select_index(int index);
    void select_id(const std::string& id);
    bool empty() const { return items_.empty(); }

    // Up/down, page up/down, home/end. Returns true when consumed.
    bool handle_key(uint32_t key);

private:
    void rebuild();
    void apply_selection(bool scroll);
    void apply_theme();
    int step(int from, int delta) const;
    static void theme_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    std::vector<ListItem> items_;
    std::vector<lv_obj_t*> rows_;
    lv_obj_t* empty_label_{nullptr};
    std::string empty_text_{"Nothing here"};
    int32_t value_width_{80};
    int selected_{-1};
    std::string restore_id_;  // selection to restore when returning to this page
};

}  // namespace view::widgets
