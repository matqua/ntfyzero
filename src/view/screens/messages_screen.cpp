// SPDX-License-Identifier: MIT

#include "messages_screen.h"

#include "icons.h"
#include "ui_format.h"
#include "util.h"

#include <ctime>

namespace screen {
namespace {

constexpr uint32_t kConfirmMs = 3000;
constexpr size_t kInboxLimit = 300;

view::widgets::AccentKind accent_for(int priority) {
    switch (priority) {
        case 1: return view::widgets::AccentKind::Disabled;
        case 2: return view::widgets::AccentKind::Info;
        case 4: return view::widgets::AccentKind::Warning;
        case 5: return view::widgets::AccentKind::Error;
        default: return view::widgets::AccentKind::Primary;
    }
}

}  // namespace

std::string message_ref(const std::string& key, const std::string& id) {
    return key + "\n" + id;
}

bool split_message_ref(const std::string& ref, std::string& key, std::string& id) {
    const auto pos = ref.rfind('\n');
    if (pos == std::string::npos) {
        return false;
    }
    key = ref.substr(0, pos);
    id = ref.substr(pos + 1);
    return true;
}

std::vector<std::pair<std::string, const core::Message*>> list_messages(
    model::Repository& repo, const std::string& topic_key) {
    std::vector<std::pair<std::string, const core::Message*>> out;
    if (topic_key.empty()) {
        for (const auto& entry : repo.inbox(kInboxLimit)) {
            out.emplace_back(entry.key, entry.message);
        }
        return out;
    }
    if (const auto* h = repo.history(topic_key)) {
        for (const auto* m : h->live_newest_first()) {
            out.emplace_back(topic_key, m);
        }
    }
    return out;
}

MessagesScreen::MessagesScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets), topic_key_(view_model.nav().topic_key) {
    init();
}

void MessagesScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectList>(content, view_model(), assets());
    list_->build();
    list_->set_value_width(56);
    list_->set_empty_text("No messages yet");

    const auto* sub = view_model().repo().find_subscription(topic_key_);
    set_title(topic_key_.empty() ? "All messages" : (sub ? sub->label() : "Messages"));

    auto& vm = view_model();
    const bool single = !topic_key_.empty();
    const auto key = topic_key_;
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {"Read",
         [&vm, key] {
             const auto n = vm.repo().mark_all_read(key);
             vm.notify_data_changed();
             vm.toast(n ? "Marked " + std::to_string(n) + " read" : "Nothing unread");
         }},
        {"Alerts",
         [&vm, key] {
             model::NavEntry entry{model::AppPage::TopicAlerts};
             entry.topic_key = key;
             vm.navigate(entry);
         },
         single},
        {"Send",
         [&vm, key] {
             model::NavEntry entry{model::AppPage::Publish};
             entry.topic_key = key;
             vm.navigate(entry);
         }},
        {"Clear", [this] { clear_all(); }},
    }});
}

void MessagesScreen::on_data_changed() {
    auto& repo = view_model().repo();
    if (!topic_key_.empty() && !repo.find_subscription(topic_key_)) {
        view_model().go_home();  // the topic was removed
        return;
    }
    const auto now = static_cast<core::UnixTime>(std::time(nullptr));
    std::vector<view::widgets::ListItem> items;
    for (const auto& [key, m] : list_messages(repo, topic_key_)) {
        const auto* sub = repo.find_subscription(key);
        const auto label = sub ? sub->label() : m->topic;
        view::widgets::ListItem item;
        item.id = message_ref(key, m->id);
        item.title = view::message_title(*m, label);
        item.icons = view::tag_icons(m->tags);
        if (m->attachment) {
            item.icons += view::icon::kPaperclip;
        }
        auto preview = view::single_line(core::first_line(core::display_body(*m)));
        if (topic_key_.empty() && !m->title.empty()) {
            preview = label + ": " + preview;
        }
        item.subtitle = preview.empty() ? " " : preview;
        item.value = view::format_short_time(m->time, now);
        item.accent = accent_for(m->priority);
        item.bold = !m->read;
        item.dim = m->read;
        items.push_back(std::move(item));
    }
    list_->set_items(std::move(items));
}

void MessagesScreen::open_selected() {
    std::string key;
    std::string id;
    if (!split_message_ref(list_->selected_id(), key, id)) {
        return;
    }
    model::NavEntry entry{model::AppPage::MessageDetail};
    entry.topic_key = key;
    entry.message_id = id;
    entry.text = topic_key_.empty() ? "inbox" : "";
    view_model().navigate(entry);
}

void MessagesScreen::clear_all() {
    const auto now = lv_tick_get();
    if (!pending_clear_ || lv_tick_diff(now, pending_clear_at_) > kConfirmMs) {
        pending_clear_ = true;
        pending_clear_at_ = now;
        view_model().toast(topic_key_.empty() ? "Press 8 again to clear all topics"
                                              : "Press 8 again to clear this topic",
                           viewmodel::ToastKind::Warning, kConfirmMs);
        return;
    }
    pending_clear_ = false;
    const auto n = view_model().repo().clear_topic(topic_key_);
    view_model().notify_data_changed();
    view_model().toast("Cleared " + std::to_string(n) + " message" + (n == 1 ? "" : "s"),
                       viewmodel::ToastKind::Success);
}

void MessagesScreen::delete_selected() {
    std::string key;
    std::string id;
    if (split_message_ref(list_->selected_id(), key, id) &&
        view_model().repo().delete_message(key, id)) {
        view_model().notify_data_changed();
        view_model().toast("Message deleted");
    }
}

bool MessagesScreen::on_key(uint32_t key) {
    if (list_->handle_key(key)) {
        return true;
    }
    switch (key) {
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            open_selected();
            return true;
        case LV_KEY_LEFT:
            view_model().back();
            return true;
        case LV_KEY_DEL:
        case 'd':
        case 'D':
            delete_selected();
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

std::vector<view::widgets::HelpRow> MessagesScreen::help_rows() const {
    return {
        {"F/X", "Select"},
        {"ENTER", "Open message"},
        {"4 / ESC", "Back"},
        {"5", "Mark all read"},
        {"6", "Topic alert settings"},
        {"7", "Publish"},
        {"8 8", "Clear all messages"},
        {"D", "Delete message"},
    };
}

}  // namespace screen
