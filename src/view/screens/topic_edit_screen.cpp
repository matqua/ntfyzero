// SPDX-License-Identifier: MIT

#include "topic_edit_screen.h"

#include "net_events.h"
#include "text_edit_popup.h"
#include "util.h"

#include <random>

namespace screen {
namespace {

constexpr const char* kServerRow = "server";
constexpr const char* kTopicRow = "topic";
constexpr const char* kNameRow = "name";
constexpr const char* kRandomRow = "random";

std::string random_topic_name() {
    static constexpr char kAlphabet[] = "abcdefghijkmnpqrstuvwxyz23456789";
    std::random_device device;
    std::mt19937 rng(device());
    std::uniform_int_distribution<size_t> pick(0, sizeof(kAlphabet) - 2);
    std::string name = "cp0-";
    for (int i = 0; i < 12; ++i) {
        name += kAlphabet[pick(rng)];
    }
    return name;
}

}  // namespace

TopicEditScreen::TopicEditScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets), key_(view_model.nav().topic_key) {
    auto& repo = view_model.repo();
    if (const auto* sub = repo.find_subscription(key_)) {
        server_ = sub->server;
        topic_ = sub->topic;
        display_name_ = sub->display_name;
    } else {
        key_.clear();
        server_ = repo.settings().app.default_server;
    }
    init();
}

void TopicEditScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectList>(content, view_model(), assets());
    list_->build();
    list_->set_value_width(190);
    set_title(key_.empty() ? "Add topic" : "Edit topic");
    auto& vm = view_model();
    set_nav({{
        {"Cancel", [&vm] { vm.back(); }},
        {},
        {},
        {},
        {"Save", [this] { save(); }},
    }});
    refresh();
    list_->select_id(key_.empty() ? kTopicRow : kNameRow);
}

void TopicEditScreen::refresh() {
    std::vector<view::widgets::ListItem> items;
    view::widgets::ListItem server;
    server.id = kServerRow;
    server.title = "Server";
    server.value = "< " + core::server_display_name(server_) + " >";
    items.push_back(server);

    view::widgets::ListItem topic;
    topic.id = kTopicRow;
    topic.title = "Topic";
    topic.value = topic_.empty() ? "(required)" : topic_;
    items.push_back(topic);

    view::widgets::ListItem name;
    name.id = kNameRow;
    name.title = "Display name";
    name.value = display_name_.empty() ? "(optional)" : display_name_;
    items.push_back(name);

    if (key_.empty()) {
        view::widgets::ListItem random;
        random.id = kRandomRow;
        random.title = "Generate a random topic name";
        random.dim = true;
        items.push_back(random);
    }
    list_->set_items(std::move(items));
}

void TopicEditScreen::cycle_server(int delta) {
    const auto& servers = view_model().repo().servers();
    if (servers.empty()) {
        return;
    }
    size_t index = 0;
    for (size_t i = 0; i < servers.size(); ++i) {
        if (servers[i].url == server_) {
            index = i;
        }
    }
    const auto count = static_cast<long>(servers.size());
    const auto next = ((static_cast<long>(index) + delta) % count + count) % count;
    server_ = servers[static_cast<size_t>(next)].url;
    force_next_save_ = false;
    refresh();
}

void TopicEditScreen::edit_selected() {
    auto* editor = view::widgets::TextEditPopup::instance();
    const auto id = list_->selected_id();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    if (id == kServerRow) {
        options.title = "Server URL (other servers: Settings)";
        options.initial = server_;
        options.hint = "e.g. https://ntfy.example.com";
        editor->open(options, guarded([this](const std::string& text) {
            const auto url = core::normalize_server_url(text);
            if (url.empty()) {
                view_model().toast("Not a valid http(s) URL", viewmodel::ToastKind::Error);
                return;
            }
            server_ = url;
            force_next_save_ = false;
            refresh();
        }));
    } else if (id == kTopicRow) {
        options.title = "Topic name";
        options.initial = topic_;
        options.hint = "Letters, digits, _ and -; up to 64";
        options.max_length = 64;
        editor->open(options, guarded([this](const std::string& text) {
            topic_ = core::trim(text);
            force_next_save_ = false;
            refresh();
        }));
    } else if (id == kNameRow) {
        options.title = "Display name";
        options.initial = display_name_;
        options.max_length = 64;
        editor->open(options, guarded([this](const std::string& text) {
            display_name_ = core::trim(text);
            refresh();
        }));
    } else if (id == kRandomRow) {
        topic_ = random_topic_name();
        force_next_save_ = false;
        refresh();
        list_->select_id(kTopicRow);
    }
}

void TopicEditScreen::save() {
    if (checking_) {
        return;
    }
    if (!core::is_valid_topic(topic_)) {
        view_model().toast("Topic: 1-64 of A-Z a-z 0-9 _ -", viewmodel::ToastKind::Error);
        list_->select_id(kTopicRow);
        return;
    }
    const auto* existing = view_model().repo().find_subscription(key_);
    const bool unchanged_target = existing && existing->server == server_ && existing->topic == topic_;
    if (unchanged_target || force_next_save_) {
        commit();
        return;
    }
    checking_ = true;
    view_model().busy_toast("Checking access...");
    view_model().check_auth(view_model().repo().server_config(server_), topic_,
                            guarded([this](const net::NetEvent& result) {
                                checking_ = false;
                                if (result.ok) {
                                    commit();
                                    return;
                                }
                                force_next_save_ = true;
                                view_model().toast("Check failed: " + result.error +
                                                       ". Press 8 again to save anyway",
                                                   viewmodel::ToastKind::Error, 5000);
                            }));
}

void TopicEditScreen::commit() {
    auto& repo = view_model().repo();
    std::string error;
    const auto key = key_.empty() ? repo.add_subscription(server_, topic_, display_name_, error)
                                  : repo.update_subscription(key_, server_, topic_, display_name_, error);
    if (key.empty()) {
        view_model().toast(error, viewmodel::ToastKind::Error);
        return;
    }
    view_model().sync_network();
    view_model().notify_data_changed();
    view_model().toast(key_.empty() ? "Subscribed to " + topic_ : "Saved", viewmodel::ToastKind::Success);
    view_model().back();
}

bool TopicEditScreen::on_key(uint32_t key) {
    if (list_->handle_key(key)) {
        return true;
    }
    const auto id = list_->selected_id();
    switch (key) {
        case LV_KEY_ENTER:
            edit_selected();
            return true;
        case LV_KEY_LEFT:
        case LV_KEY_RIGHT:
            if (id == kServerRow) {
                cycle_server(key == LV_KEY_LEFT ? -1 : 1);
            }
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

std::vector<view::widgets::HelpRow> TopicEditScreen::help_rows() const {
    return {
        {"F/X", "Select field"},
        {"ENTER", "Edit field"},
        {"Z/C", "Change server"},
        {"4 / ESC", "Cancel"},
        {"8", "Check access and save"},
    };
}

}  // namespace screen
