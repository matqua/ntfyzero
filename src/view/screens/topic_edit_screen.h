// SPDX-License-Identifier: MIT
// Add or edit a topic subscription. Saving runs an auth check first.

#pragma once

#include "base_screen.h"
#include "select_list.h"

#include <memory>
#include <string>

namespace screen {

class TopicEditScreen : public BaseScreen {
public:
    TopicEditScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "TOPIC"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void refresh();
    void edit_selected();
    void cycle_server(int delta);
    void save();
    void commit();

    std::string key_;  // empty when adding
    std::string server_;
    std::string topic_;
    std::string display_name_;
    std::unique_ptr<view::widgets::SelectList> list_;
    bool checking_{false};
    bool force_next_save_{false};
};

}  // namespace screen
