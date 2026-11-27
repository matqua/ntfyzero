// SPDX-License-Identifier: MIT

#include "topics_screen.h"

#include "icons.h"
#include "net_events.h"
#include "ui_format.h"
#include "util.h"

#include <ctime>

namespace screen {
namespace {

constexpr const char* kAllId = "*all";
constexpr uint32_t kConfirmMs = 3000;

}  // namespace

TopicsScreen::TopicsScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void TopicsScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectList>(content, view_model(), assets());
    list_->build();
    list_->set_value_width(60);
    set_title("ntfyzero");
    update_nav();
}

void TopicsScreen::update_nav() {
    auto& vm = view_model();
    set_nav({{
        {"Add", [&vm] { vm.navigate({model::AppPage::TopicEdit}); }},
        {"Send",
         [this] {
             model::NavEntry entry{model::AppPage::Publish};
             const auto id = list_->selected_id();
             entry.topic_key = id == kAllId ? "" : id;
             view_model().navigate(entry);
         }},
        {"Mute", [this] { cycle_mute(); }},
        {"Setup", [&vm] { vm.navigate({model::AppPage::Settings}); }},
        {"Quit", [&vm] { vm.request_quit(); }},
    }});
}

void TopicsScreen::on_data_changed() {
    auto& repo = view_model().repo();
    const auto now = static_cast<core::UnixTime>(std::time(nullptr));
    std::vector<view::widgets::ListItem> items;

    view::widgets::ListItem all;
    all.id = kAllId;
    all.icons = view::icon::kTray;
    all.title = "All messages";
    const auto total = repo.total_unread();
    all.badge = total ? std::to_string(total) : "";
    all.bold = total > 0;
    items.push_back(all);

    const auto& status = view_model().server_status();
    for (const auto& sub : repo.subscriptions()) {
        const auto key = model::topic_key(sub.server, sub.topic);
        view::widgets::ListItem item;
        item.id = key;
        item.title = sub.label();
        if (sub.server != repo.settings().app.default_server) {
            item.title += "  @" + core::server_display_name(sub.server);
        }
        const auto unread = repo.unread_count(key);
        item.badge = unread ? std::to_string(unread) : "";
        item.bold = unread > 0;

        if (sub.alerts.is_muted(now)) {
            item.icons += view::icon::kBellSlash;
        }
        const auto it = status.find(sub.server);
        if (!sub.history_fetched) {
            item.icons += view::icon::kArrowsClockwise;
        } else if (it != status.end()) {
            const auto state = static_cast<net::ConnectionState>(it->second.state);
            if (state == net::ConnectionState::AuthFailed) {
                item.icons += view::icon::kCloudWarning;
            } else if (state != net::ConnectionState::Connected) {
                item.icons += view::icon::kCloudSlash;
            }
        }

        if (const auto* h = repo.history(key); h) {
            if (const auto* latest = h->latest_live()) {
                item.value = view::format_short_time(latest->time, now);
                item.subtitle = view::single_line(
                    latest->title.empty() ? core::first_line(core::display_body(*latest))
                                          : latest->title);
                item.accent = latest->priority >= 5   ? view::widgets::AccentKind::Error
                              : latest->priority == 4 ? view::widgets::AccentKind::Warning
                                                      : view::widgets::AccentKind::None;
            } else {
                item.subtitle = "No messages";
            }
        }
        if (item.subtitle.empty()) {
            item.subtitle = " ";
        }
        items.push_back(std::move(item));
    }
    if (repo.subscriptions().empty()) {
        view::widgets::ListItem hint;  // not selectable
        hint.id = "*hint";
        hint.title = "Press 4 to add a topic";
        hint.dim = true;
        hint.header = true;
        items.push_back(hint);
    }
    list_->set_items(std::move(items));
}

void TopicsScreen::open_selected() {
    const auto id = list_->selected_id();
    if (id.empty() || id == "*hint") {
        return;
    }
    model::NavEntry entry{model::AppPage::Messages};
    entry.topic_key = id == kAllId ? "" : id;
    view_model().navigate(entry);
}

void TopicsScreen::cycle_mute() {
    const auto id = list_->selected_id();
    auto& repo = view_model().repo();
    const auto* sub = repo.find_subscription(id);
    if (!sub) {
        view_model().toast("Select a topic to mute");
        return;
    }
    const auto now = static_cast<core::UnixTime>(std::time(nullptr));
    auto overrides = sub->alerts;
    overrides.muted_until = view::next_mute(overrides.muted_until, now);
    repo.set_alert_overrides(id, overrides);
    const auto text = view::mute_text(overrides.muted_until, now);
    view_model().toast(sub->label() + ": " + (text.empty() ? "alerts on" : text));
    view_model().notify_data_changed();
}

void TopicsScreen::remove_selected() {
    const auto id = list_->selected_id();
    auto& repo = view_model().repo();
    const auto* sub = repo.find_subscription(id);
    if (!sub) {
        return;
    }
    const auto now = lv_tick_get();
    if (pending_remove_ != id || lv_tick_diff(now, pending_remove_at_) > kConfirmMs) {
        pending_remove_ = id;
        pending_remove_at_ = now;
        view_model().toast("Press D again to remove " + sub->label(),
                           viewmodel::ToastKind::Warning, kConfirmMs);
        return;
    }
    const auto label = sub->label();
    pending_remove_.clear();
    repo.remove_subscription(id);
    view_model().sync_network();
    view_model().notify_data_changed();
    view_model().toast("Removed " + label, viewmodel::ToastKind::Success);
}

bool TopicsScreen::on_key(uint32_t key) {
    if (list_->handle_key(key)) {
        return true;
    }
    const auto id = list_->selected_id();
    const bool is_topic = view_model().repo().find_subscription(id) != nullptr;
    switch (key) {
        case LV_KEY_ENTER:
        case LV_KEY_RIGHT:
            open_selected();
            return true;
        case LV_KEY_ESC:
            return true;  // the shell handles hold-to-quit on the home screen
        case 'e':
        case 'E':
            if (is_topic) {
                model::NavEntry entry{model::AppPage::TopicEdit};
                entry.topic_key = id;
                view_model().navigate(entry);
            }
            return true;
        case 'a':
        case 'A':
            if (is_topic) {
                model::NavEntry entry{model::AppPage::TopicAlerts};
                entry.topic_key = id;
                view_model().navigate(entry);
            }
            return true;
        case 'd':
        case 'D':
            remove_selected();
            return true;
        case 'u':
        case 'U':
        case 'n':
        case 'N':
            if (is_topic) {
                view_model().repo().move_subscription(id, (key == 'u' || key == 'U') ? -1 : 1);
                view_model().notify_data_changed();
            }
            return true;
        default:
            return false;
    }
}

std::vector<view::widgets::HelpRow> TopicsScreen::help_rows() const {
    return {
        {"F/X", "Select"},
        {"ENTER", "Open topic"},
        {"4", "Add topic"},
        {"5", "Publish to topic"},
        {"6", "Mute: 30m, 1h, 8h, always, off"},
        {"7", "Settings"},
        {"8", "Quit"},
        {"E", "Edit topic"},
        {"A", "Topic alert settings"},
        {"D D", "Remove topic"},
        {"U / N", "Move topic up / down"},
        {"HOLD ESC", "Quit"},
    };
}

}  // namespace screen
