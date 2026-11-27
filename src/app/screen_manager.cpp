/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "screen_manager.h"

#include "about_screen.h"
#include "alert_settings_screen.h"
#include "app_settings_screen.h"
#include "attachment_screen.h"
#include "message_actions_screen.h"
#include "message_detail_screen.h"
#include "messages_screen.h"
#include "publish_screen.h"
#include "server_edit_screen.h"
#include "server_list_screen.h"
#include "settings_screen.h"
#include "topic_alerts_screen.h"
#include "topic_edit_screen.h"
#include "topics_screen.h"
#include "url_screen.h"

namespace app {
namespace {

void flush_requested_page_async(void* user_data) {
    if (auto* manager = static_cast<ScreenManager*>(user_data)) {
        manager->flush_requested_page();
    }
}

void nav_observer(lv_observer_t* observer, lv_subject_t*) {
    if (auto* manager = static_cast<ScreenManager*>(lv_observer_get_target(observer))) {
        manager->request_rebuild();
    }
}

}  // namespace

ScreenManager::ScreenManager(viewmodel::BaseViewModel& view_model, AssetManager& assets)
    : view_model_(view_model), assets_(assets) {}

ScreenManager::~ScreenManager() {
    lv_async_call_cancel(flush_requested_page_async, this);
    if (nav_observer_) {
        lv_observer_remove(nav_observer_);
        nav_observer_ = nullptr;
    }
}

void ScreenManager::start() {
    if (nav_observer_) {
        return;
    }
    // Fires once immediately, building the first screen.
    nav_observer_ = lv_subject_add_observer_with_target(view_model_.nav_version_subject(),
                                                        nav_observer, this, nullptr);
}

void ScreenManager::request_rebuild() {
    if (switch_scheduled_) {
        return;
    }
    switch_scheduled_ = lv_async_call(flush_requested_page_async, this) == LV_RESULT_OK;
}

void ScreenManager::flush_requested_page() {
    switch_scheduled_ = false;
    load_screen(create_screen(view_model_.current_page()));
}

std::unique_ptr<screen::BaseScreen> ScreenManager::create_screen(model::AppPage page) {
    switch (page) {
        case model::AppPage::Topics:
            return std::make_unique<screen::TopicsScreen>(view_model_, assets_);
        case model::AppPage::Messages:
            return std::make_unique<screen::MessagesScreen>(view_model_, assets_);
        case model::AppPage::MessageDetail:
            return std::make_unique<screen::MessageDetailScreen>(view_model_, assets_);
        case model::AppPage::MessageActions:
            return std::make_unique<screen::MessageActionsScreen>(view_model_, assets_);
        case model::AppPage::UrlView:
            return std::make_unique<screen::UrlScreen>(view_model_, assets_);
        case model::AppPage::AttachmentView:
            return std::make_unique<screen::AttachmentScreen>(view_model_, assets_);
        case model::AppPage::TopicEdit:
            return std::make_unique<screen::TopicEditScreen>(view_model_, assets_);
        case model::AppPage::TopicAlerts:
            return std::make_unique<screen::TopicAlertsScreen>(view_model_, assets_);
        case model::AppPage::Settings:
            return std::make_unique<screen::SettingsScreen>(view_model_, assets_);
        case model::AppPage::AlertSettings:
            return std::make_unique<screen::AlertSettingsScreen>(view_model_, assets_);
        case model::AppPage::Publish:
            return std::make_unique<screen::PublishScreen>(view_model_, assets_);
        case model::AppPage::ServerList:
            return std::make_unique<screen::ServerListScreen>(view_model_, assets_);
        case model::AppPage::ServerEdit:
            return std::make_unique<screen::ServerEditScreen>(view_model_, assets_);
        case model::AppPage::AppSettings:
            return std::make_unique<screen::AppSettingsScreen>(view_model_, assets_);
        case model::AppPage::About:
            return std::make_unique<screen::AboutScreen>(view_model_, assets_);
    }
    return nullptr;
}

lv_obj_t* ScreenManager::current_screen() const {
    return current_screen_ ? current_screen_->root() : nullptr;
}

bool ScreenManager::dispatch_key(uint32_t key) {
    if (!current_screen_ || switch_scheduled_) {
        // A switch is pending; drop keys meant for the outgoing screen.
        return switch_scheduled_;
    }
    return current_screen_->on_key(key);
}

void ScreenManager::load_screen(std::unique_ptr<screen::BaseScreen> next_screen) {
    if (!next_screen || !next_screen->root()) {
        return;
    }
    lv_screen_load(next_screen->root());
    current_screen_ = std::move(next_screen);
}

}  // namespace app
