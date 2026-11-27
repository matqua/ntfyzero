// SPDX-License-Identifier: MIT
// Home screen: "All messages" plus one row per subscribed topic.

#pragma once

#include "base_screen.h"
#include "select_list.h"

#include <memory>

namespace screen {

class TopicsScreen : public BaseScreen {
public:
    TopicsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "TOPICS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void on_data_changed() override;
    void open_selected();
    void cycle_mute();
    void remove_selected();
    void update_nav();

    std::unique_ptr<view::widgets::SelectList> list_;
    std::string pending_remove_;
    uint32_t pending_remove_at_{0};
};

}  // namespace screen
