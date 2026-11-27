/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <string>
#include <vector>

namespace model {

enum class AppPage {
    Topics = 0,
    Messages,
    MessageDetail,
    UrlView,
    TopicEdit,
    TopicAlerts,
    Publish,
    Settings,
    AlertSettings,
    AppSettings,
    ServerList,
    ServerEdit,
    About,
    AttachmentView,
    MessageActions,
};

// One entry of the navigation stack. Fields are interpreted per page.
struct NavEntry {
    AppPage page{AppPage::Topics};
    std::string topic_key;   // Messages ("" = all topics), MessageDetail, TopicEdit ("" = new), ...
    std::string message_id;  // MessageDetail, AttachmentView, MessageActions
    std::string text;        // UrlView: the URL or text; ServerEdit: server URL ("" = new)
    std::string label;       // UrlView: caption
    std::string selection;   // ID of the selected list row, restored on return
};

// UI state that is not ntfy data: theme and navigation.
class BaseModel {
public:
    BaseModel();

    bool dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    const NavEntry& current() const { return stack_.back(); }
    AppPage current_page() const { return stack_.back().page; }
    size_t depth() const { return stack_.size(); }
    void push(NavEntry entry);
    void replace(NavEntry entry);
    bool pop();  // false at the root
    void reset(NavEntry root);
    // Updates the message shown by a MessageDetail entry in place (e.g. "Next").
    void set_current_message(const std::string& key, const std::string& message_id);
    void set_current_selection(const std::string& id) { stack_.back().selection = id; }

private:
    bool dark_mode_ = false;
    std::vector<NavEntry> stack_;
};

}  // namespace model
