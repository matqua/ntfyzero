// SPDX-License-Identifier: MIT
// Compose and send a message to a subscribed topic: title, message, priority and tags.

#pragma once

#include "form_screen.h"

#include <string>

namespace screen {

class PublishScreen : public FormScreen {
public:
    PublishScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "PUBLISH"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;

private:
    void cycle_topic(int delta);
    void edit_title();
    void edit_message();
    void edit_tags();
    void send();
    // Leaves the screen; with an unsent message, only on a second press.
    void cancel();

    std::string key_;  // target subscription
    std::string title_;
    std::string message_;
    std::string tags_;
    int priority_{3};
    bool sending_{false};
    uint32_t cancel_pressed_at_{0};
};

}  // namespace screen
