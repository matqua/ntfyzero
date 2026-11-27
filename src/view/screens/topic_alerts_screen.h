// SPDX-License-Identifier: MIT
// Per-topic alert overrides (PLAN section 4, "Per topic" column). "Inherit" rows show the
// current global value and follow later changes to it.

#pragma once

#include "form_screen.h"

namespace screen {

class TopicAlertsScreen : public FormScreen {
public:
    TopicAlertsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    std::string help_name() const override { return "TOPIC ALERTS"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

protected:
    void build_form() override;
    std::vector<FormRow> rows() override;
    void commit() override;

private:
    void reset();
    void test(int priority);

    std::string key_;
    core::TopicAlertOverrides overrides_;
};

}  // namespace screen
