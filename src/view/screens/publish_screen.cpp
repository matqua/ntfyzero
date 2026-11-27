// SPDX-License-Identifier: MIT

#include "publish_screen.h"

#include "alert_options.h"
#include "icons.h"
#include "net_service.h"
#include "text_edit_popup.h"
#include "ui_format.h"
#include "util.h"

namespace screen {
namespace {

constexpr const char* kTopicRow = "topic";
constexpr const char* kTitleRow = "title";
constexpr const char* kMessageRow = "message";
constexpr const char* kPriorityRow = "priority";
constexpr const char* kTagsRow = "tags";
constexpr const char* kSendRow = "send";
constexpr uint32_t kConfirmMs = 3000;

}  // namespace

PublishScreen::PublishScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FormScreen(view_model, assets) {
    const auto& repo = view_model.repo();
    key_ = view_model.nav().topic_key;
    if (!repo.find_subscription(key_)) {
        key_.clear();
        if (!repo.subscriptions().empty()) {
            const auto& first = repo.subscriptions().front();
            key_ = model::topic_key(first.server, first.topic);
        }
    }
    set_value_width(190);
    init();
}

void PublishScreen::build_form() {
    set_title("Publish");
    set_empty_text("No topics yet.\nAdd one on the topic list (key 4).");
    set_nav({{
        {"Cancel", [this] { cancel(); }},
        {},
        {},
        {},
        {"Send", [this] { send(); }, !key_.empty()},
    }});
    select_row(kMessageRow);
}

std::vector<FormRow> PublishScreen::rows() {
    auto& repo = view_model().repo();
    const auto* sub = repo.find_subscription(key_);
    if (!sub) {
        return {};
    }
    std::string target = sub->label();
    if (sub->server != repo.settings().app.default_server) {
        target += " @" + core::server_display_name(sub->server);
    }
    std::vector<FormRow> rows;
    const bool several = repo.subscriptions().size() > 1;
    rows.push_back({kTopicRow, "To", target,
                    several ? std::function<void(int)>([this](int d) { cycle_topic(d); }) : nullptr,
                    several ? nullptr : std::function<void()>([] {})});
    rows.push_back({kTitleRow, "Title", title_.empty() ? "(optional)" : view::single_line(title_),
                    nullptr, [this] { edit_title(); }});
    std::string body = view::single_line(core::first_line(message_));
    if (core::trim(message_) != core::first_line(message_)) {  // more than one line
        body += " ...";
    }
    rows.push_back({kMessageRow, "Message", message_.empty() ? "(required)" : body, nullptr,
                    [this] { edit_message(); }});
    rows.push_back({kPriorityRow, "Priority", alert_options::priority_label(priority_),
                    [this](int d) { priority_ = cycle_index(priority_ - 1, d, 5) + 1; }});
    std::string tags;
    for (const auto& tag : core::split_list(tags_)) {
        tags += (tags.empty() ? "" : ", ") + tag;
    }
    rows.push_back({kTagsRow, "Tags", tags.empty() ? "(optional)" : tags, nullptr, [this] { edit_tags(); }});
    rows.push_back({kSendRow, std::string(view::icon::kPaperPlane) + "  Send", sending_ ? "Sending..." : "",
                    nullptr, [this] { send(); }});
    return rows;
}

void PublishScreen::cycle_topic(int delta) {
    const auto& subs = view_model().repo().subscriptions();
    int index = 0;
    for (size_t i = 0; i < subs.size(); ++i) {
        if (model::topic_key(subs[i].server, subs[i].topic) == key_) {
            index = static_cast<int>(i);
        }
    }
    const auto& next = subs[static_cast<size_t>(cycle_index(index, delta, static_cast<int>(subs.size())))];
    key_ = model::topic_key(next.server, next.topic);
}

void PublishScreen::edit_title() {
    auto* editor = view::widgets::TextEditPopup::instance();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    options.title = "Title";
    options.initial = title_;
    options.max_length = 250;
    editor->open(options, guarded([this](const std::string& text) {
        title_ = core::trim(text);
        changed();
    }));
}

void PublishScreen::edit_message() {
    auto* editor = view::widgets::TextEditPopup::instance();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    options.title = "Message";
    options.initial = message_;
    options.multiline = true;
    options.max_length = 4096;
    editor->open(options, guarded([this](const std::string& text) {
        message_ = text;
        changed();
    }));
}

void PublishScreen::edit_tags() {
    auto* editor = view::widgets::TextEditPopup::instance();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    options.title = "Tags";
    options.initial = tags_;
    options.hint = "Comma separated, e.g. warning,backup";
    options.max_length = 200;
    editor->open(options, guarded([this](const std::string& text) {
        tags_ = core::trim(text);
        changed();
    }));
}

void PublishScreen::send() {
    if (sending_) {
        return;
    }
    auto& vm = view_model();
    auto& repo = vm.repo();
    const auto* sub = repo.find_subscription(key_);
    if (!sub) {
        vm.toast("No topic to send to", viewmodel::ToastKind::Error);
        return;
    }
    if (core::trim(message_).empty()) {
        vm.toast("Write a message first", viewmodel::ToastKind::Error);
        select_row(kMessageRow);
        return;
    }
    net::PublishRequest request;
    request.topic = sub->topic;
    request.message = message_;
    request.title = title_;
    request.priority = priority_;
    request.tags = core::split_list(tags_);
    const auto label = sub->label();
    sending_ = true;
    refresh();
    vm.busy_toast("Sending to " + label + "...");
    vm.publish(repo.server_config(sub->server), request,
               guarded([this, label](const net::NetEvent& result) {
                   sending_ = false;
                   if (result.ok) {
                       view_model().toast("Sent to " + label, viewmodel::ToastKind::Success);
                       view_model().back();
                       return;
                   }
                   refresh();
                   view_model().toast("Not sent: " + result.error, viewmodel::ToastKind::Error, 5000);
               }));
}

void PublishScreen::cancel() {
    const auto now = lv_tick_get();
    const bool draft = !core::trim(message_).empty() || !title_.empty() || !tags_.empty();
    if (draft && (cancel_pressed_at_ == 0 || lv_tick_diff(now, cancel_pressed_at_) > kConfirmMs)) {
        cancel_pressed_at_ = now;
        view_model().toast("Press again to discard this message", viewmodel::ToastKind::Warning, kConfirmMs);
        return;
    }
    view_model().back();
}

bool PublishScreen::on_key(uint32_t key) {
    if (key == LV_KEY_ESC) {
        cancel();
        return true;
    }
    return FormScreen::on_key(key);
}

std::vector<view::widgets::HelpRow> PublishScreen::help_rows() const {
    return {
        {"F/X", "Select field"},
        {"ENTER", "Edit field"},
        {"Z/C", "Change topic or priority"},
        {"8", "Send"},
        {"4 / ESC", "Cancel (press twice to discard text)"},
        {"", "Message editor: TAB saves, ENTER adds a line"},
    };
}

}  // namespace screen
