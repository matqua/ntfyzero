// SPDX-License-Identifier: MIT

#include "server_list_screen.h"

#include "icons.h"
#include "net_events.h"
#include "servers.h"
#include "util.h"

namespace screen {
namespace {

constexpr uint32_t kConfirmMs = 3000;

std::string topic_count(size_t count) {
    return std::to_string(count) + (count == 1 ? " topic" : " topics");
}

}  // namespace

ServerListScreen::ServerListScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void ServerListScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectList>(content, view_model(), assets());
    list_->build();
    list_->set_value_width(70);
    set_title("Servers");
    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {"Add", [&vm] { vm.navigate({model::AppPage::ServerEdit}); }},
        {"Default", [this] { make_default(); }},
        {},
        {},
    }});
}

void ServerListScreen::on_data_changed() {
    auto& repo = view_model().repo();
    const auto& status = view_model().server_status();
    std::vector<view::widgets::ListItem> items;
    for (const auto& server : repo.servers()) {
        view::widgets::ListItem item;
        item.id = server.url;
        item.title = core::server_display_name(server.url);
        if (server.auth != core::AuthType::None) {
            item.icons = view::icon::kLockKey;
        }
        if (server.url == repo.settings().app.default_server) {
            item.value = "default";
        }

        std::string detail = core::describe_auth(server);
        const auto topics = repo.server_topics(server.url).size();
        detail += ", " + topic_count(topics);
        if (!server.verify_tls) {
            detail += ", TLS not checked";
        }
        const auto it = status.find(server.url);
        if (it != status.end()) {
            switch (static_cast<net::ConnectionState>(it->second.state)) {
                case net::ConnectionState::Connected:
                    item.icons += view::icon::kCloudCheck;
                    break;
                case net::ConnectionState::AuthFailed:
                    item.icons += view::icon::kCloudWarning;
                    item.accent = view::widgets::AccentKind::Error;
                    detail = "Login failed: " + it->second.error;
                    break;
                case net::ConnectionState::Retrying:
                    item.icons += view::icon::kCloudSlash;
                    item.accent = view::widgets::AccentKind::Warning;
                    detail = "Retrying: " + it->second.error;
                    break;
                default:
                    item.icons += view::icon::kCloudSlash;
                    break;
            }
        }
        item.subtitle = detail;
        items.push_back(std::move(item));
    }
    list_->set_items(std::move(items));
}

void ServerListScreen::edit_selected() {
    const auto id = list_->selected_id();
    if (id.empty()) {
        return;
    }
    model::NavEntry entry{model::AppPage::ServerEdit};
    entry.text = id;
    view_model().navigate(entry);
}

void ServerListScreen::make_default() {
    const auto id = list_->selected_id();
    if (view_model().repo().set_default_server(id)) {
        view_model().notify_data_changed();
        view_model().toast("New topics will use " + core::server_display_name(id),
                           viewmodel::ToastKind::Success);
    }
}

void ServerListScreen::remove_selected() {
    const auto id = list_->selected_id();
    auto& repo = view_model().repo();
    if (!repo.find_server(id)) {
        return;
    }
    // Check first, so the confirmation prompt only appears when removal is possible.
    if (repo.server_in_use(id)) {
        view_model().toast("Remove its topics first", viewmodel::ToastKind::Error);
        return;
    }
    if (id == repo.settings().app.default_server) {
        view_model().toast("Choose another default server first (6)", viewmodel::ToastKind::Error);
        return;
    }
    const auto now = lv_tick_get();
    if (pending_remove_ != id || lv_tick_diff(now, pending_remove_at_) > kConfirmMs) {
        pending_remove_ = id;
        pending_remove_at_ = now;
        view_model().toast("Press D again to remove " + core::server_display_name(id),
                           viewmodel::ToastKind::Warning, kConfirmMs);
        return;
    }
    pending_remove_.clear();
    std::string error;
    if (!repo.remove_server(id, error)) {
        view_model().toast(error, viewmodel::ToastKind::Error);
        return;
    }
    view_model().notify_data_changed();
    view_model().toast("Removed " + core::server_display_name(id), viewmodel::ToastKind::Success);
}

void ServerListScreen::reconnect_selected() {
    const auto id = list_->selected_id();
    if (view_model().repo().server_topics(id).empty()) {
        view_model().toast("No topics on this server");
        return;
    }
    view_model().reconnect(id);
    view_model().toast("Reconnecting to " + core::server_display_name(id));
}

bool ServerListScreen::on_key(uint32_t key) {
    if (list_->handle_key(key)) {
        return true;
    }
    switch (key) {
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
        case 'e':
        case 'E':
            edit_selected();
            return true;
        case 'd':
        case 'D':
            remove_selected();
            return true;
        case 'r':
        case 'R':
            reconnect_selected();
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

std::vector<view::widgets::HelpRow> ServerListScreen::help_rows() const {
    return {
        {"F/X", "Select server"},
        {"ENTER / E", "Edit server and login"},
        {"5", "Add server"},
        {"6", "Use for new topics (default)"},
        {"R", "Reconnect now"},
        {"D D", "Remove (only without topics)"},
        {"4 / ESC", "Back"},
    };
}

}  // namespace screen
