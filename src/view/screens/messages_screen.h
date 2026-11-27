// SPDX-License-Identifier: MIT
// Message list for one topic, or for all topics when the nav entry's topic_key is empty.

#pragma once

#include "base_screen.h"
#include "select_list.h"

#include <memory>
#include <string>

namespace screen {

// Message IDs in a list are qualified with their topic key: "<key>\n<id>".
std::string message_ref(const std::string& key, const std::string& id);
bool split_message_ref(const std::string& ref, std::string& key, std::string& id);

// Messages for a list context, newest first, as (topic key, message) pairs.
std::vector<std::pair<std::string, const core::Message*>> list_messages(
    model::Repository& repo, const std::string& topic_key);

class MessagesScreen : public BaseScreen {
public:
    MessagesScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "MESSAGES"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void on_data_changed() override;
    void open_selected();
    void clear_all();
    void delete_selected();

    std::string topic_key_;
    std::unique_ptr<view::widgets::SelectList> list_;
    uint32_t pending_clear_at_{0};
    bool pending_clear_{false};
};

}  // namespace screen
