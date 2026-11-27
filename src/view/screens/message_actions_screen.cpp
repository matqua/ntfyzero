// SPDX-License-Identifier: MIT

#include "message_actions_screen.h"

#include "icons.h"
#include "net_events.h"
#include "ui_format.h"

namespace screen {
namespace {

constexpr const char* kClickId = "click";

std::string action_id(size_t index) {
    return "a" + std::to_string(index);
}

}  // namespace

void show_url(viewmodel::BaseViewModel& view_model, const std::string& text, const std::string& caption) {
    model::NavEntry entry{model::AppPage::UrlView};
    entry.text = text;
    entry.label = caption;
    view_model.navigate(entry);
}

MessageActionsScreen::MessageActionsScreen(viewmodel::BaseViewModel& view_model,
                                           app::AssetManager& assets)
    : BaseScreen(view_model, assets),
      topic_key_(view_model.nav().topic_key),
      message_id_(view_model.nav().message_id) {
    init();
}

const core::Message* MessageActionsScreen::message() const {
    auto& repo = const_cast<MessageActionsScreen*>(this)->view_model().repo();
    const auto* h = repo.history(topic_key_);
    const auto* m = h ? h->find(message_id_) : nullptr;
    return m && !m->deleted ? m : nullptr;
}

void MessageActionsScreen::build_content(lv_obj_t* content) {
    list_ = std::make_unique<view::widgets::SelectList>(content, view_model(), assets());
    list_->build();
    list_->set_value_width(64);
    list_->set_empty_text("No actions");
    set_title("Actions");
    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {"Run", [this] { run_selected(); }},
        {},
        {},
        {},
    }});
}

void MessageActionsScreen::on_data_changed() {
    if (!message()) {
        view_model().back();
        return;
    }
    refresh();
}

void MessageActionsScreen::refresh() {
    const auto* m = message();
    if (!m) {
        return;
    }
    std::vector<view::widgets::ListItem> items;
    if (!m->click.empty()) {
        view::widgets::ListItem item;
        item.id = kClickId;
        item.icons = view::icon::kLink;
        item.title = "Open link";
        item.subtitle = view::single_line(m->click);
        item.value = "Link";
        items.push_back(std::move(item));
    }
    for (size_t i = 0; i < m->actions.size(); ++i) {
        const auto& action = m->actions[i];
        view::widgets::ListItem item;
        item.id = action_id(i);
        item.title = action.label.empty() ? core::action_type_name(action.type) : action.label;
        switch (action.type) {
            case core::ActionType::View:
                item.icons = view::icon::kArrowSquareOut;
                item.subtitle = view::single_line(action.url);
                item.value = "Link";
                break;
            case core::ActionType::Http:
                item.icons = view::icon::kLightning;
                item.subtitle = view::single_line(action.effective_method() + " " + action.url);
                item.value = "Run";
                break;
            case core::ActionType::Copy:
                item.icons = view::icon::kCopy;
                item.subtitle = view::single_line(action.value);
                item.value = "Show";
                break;
            default:
                item.icons = view::icon::kMegaphone;
                item.subtitle = "Not supported on this device";
                item.dim = true;
                break;
        }
        if (item.subtitle.empty()) {
            item.subtitle = " ";
        }
        if (const auto it = status_.find(item.id); it != status_.end()) {
            item.value = it->second;
        }
        items.push_back(std::move(item));
    }
    list_->set_items(std::move(items));
    nav_bar().set_enabled(1, !list_->empty());
}

void MessageActionsScreen::run_selected() {
    const auto* m = message();
    if (!m || list_->empty()) {
        return;
    }
    const auto id = list_->selected_id();
    if (id == kClickId) {
        show_url(view_model(), m->click, "Link");
        return;
    }
    for (size_t i = 0; i < m->actions.size(); ++i) {
        if (action_id(i) != id) {
            continue;
        }
        const auto action = m->actions[i];
        const auto label = action.label.empty() ? std::string("Action") : action.label;
        switch (action.type) {
            case core::ActionType::View:
                show_url(view_model(), action.url, label);
                return;
            case core::ActionType::Copy:
                show_url(view_model(), action.value, label);
                return;
            case core::ActionType::Http: {
                if (status_[id] == "Running") {
                    view_model().toast(label + " is still running");
                    return;
                }
                status_[id] = "Running";
                refresh();
                auto& vm = view_model();
                // The toast reports the result even after this screen has closed.
                auto set_status = guarded([this, id](const std::string& status) {
                    status_[id] = status;
                    refresh();
                });
                vm.run_http_action(action, [&vm, label, set_status](const net::NetEvent& result) {
                    if (result.ok) {
                        vm.toast(label + ": done (HTTP " + std::to_string(result.status) + ")",
                                 viewmodel::ToastKind::Success);
                    } else {
                        vm.toast(label + " failed: " + result.error, viewmodel::ToastKind::Error, 5000);
                    }
                    set_status(std::string(result.ok ? "Done" : "Failed"));
                });
                return;
            }
            default:
                view_model().toast("Broadcast actions are not supported on this device",
                                   viewmodel::ToastKind::Warning);
                return;
        }
    }
}

bool MessageActionsScreen::on_key(uint32_t key) {
    if (key == LV_KEY_ENTER || key == LV_KEY_RIGHT) {
        run_selected();
        return true;
    }
    if (key == LV_KEY_LEFT) {
        view_model().back();
        return true;
    }
    if (list_ && list_->handle_key(key)) {
        return true;
    }
    return BaseScreen::on_key(key);
}

std::vector<view::widgets::HelpRow> MessageActionsScreen::help_rows() const {
    return {
        {"F/X", "Select"},
        {"5 / ENTER", "Open link, show value or run request"},
        {"4 / ESC", "Back"},
        {"", "Requests run once per press; the result shows as a toast"},
    };
}

}  // namespace screen
