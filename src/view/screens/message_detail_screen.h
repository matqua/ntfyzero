// SPDX-License-Identifier: MIT
// Full message: title, body, time, priority, tags, click URL, actions and attachment.

#pragma once

#include "base_screen.h"

#include <string>

namespace screen {

class MessageDetailScreen : public BaseScreen {
public:
    MessageDetailScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "MESSAGE"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void on_data_changed() override;
    const core::Message* message() const;
    void render();
    void open_actions();
    void open_attachment();
    void delete_message();
    void show_next();

    std::string topic_key_;
    std::string message_id_;
    bool from_inbox_{false};
    lv_obj_t* scroll_{nullptr};
    bool rendered_{false};
};

}  // namespace screen
