// SPDX-License-Identifier: MIT
// Add or edit a server: URL, login (none, username and password, or access token) and TLS
// verification. Edits are a draft until Save; Test checks the draft against the server.

#pragma once

#include "form_screen.h"

#include <string>

namespace screen {

class ServerEditScreen : public FormScreen {
public:
    ServerEditScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    std::string help_name() const override { return "SERVER"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;

private:
    void edit_field(const std::string& title,
                    std::string* field,
                    const std::string& hint,
                    bool password);
    void edit_url();
    core::ServerConfig cleaned() const;
    void test();
    void save();

    std::string old_url_;  // empty when adding
    core::ServerConfig draft_;
    bool testing_{false};
    std::string test_result_;
};

}  // namespace screen
