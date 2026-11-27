// SPDX-License-Identifier: MIT
// Configured servers with login type, topic count and connection state.

#pragma once

#include "base_screen.h"
#include "select_list.h"

#include <memory>
#include <string>

namespace screen {

class ServerListScreen : public BaseScreen {
public:
    ServerListScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "SERVERS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void on_data_changed() override;
    void edit_selected();
    void make_default();
    void remove_selected();
    void reconnect_selected();

    std::unique_ptr<view::widgets::SelectList> list_;
    std::string pending_remove_;
    uint32_t pending_remove_at_{0};
};

}  // namespace screen
