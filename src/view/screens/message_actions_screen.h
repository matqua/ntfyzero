// SPDX-License-Identifier: MIT
// A message's click URL and action buttons. view/copy open the URL/QR screen, http runs the
// request with a result toast, broadcast is listed as unsupported.

#pragma once

#include "base_screen.h"
#include "select_list.h"

#include <map>
#include <memory>
#include <string>

namespace screen {

class MessageActionsScreen : public BaseScreen {
public:
    MessageActionsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "ACTIONS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    void build_content(lv_obj_t* content) override;
    void on_data_changed() override;
    const core::Message* message() const;
    void refresh();
    void run_selected();

    std::string topic_key_;
    std::string message_id_;
    std::unique_ptr<view::widgets::SelectList> list_;
    std::map<std::string, std::string> status_;  // row ID -> "Running", "Done", "Failed"
};

// Opens the URL/QR screen for a URL or text value.
void show_url(viewmodel::BaseViewModel& view_model, const std::string& text, const std::string& caption);

}  // namespace screen
