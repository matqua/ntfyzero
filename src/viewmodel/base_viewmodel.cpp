/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_viewmodel.h"

#include "net_service.h"

#include <algorithm>
#include <ctime>

namespace viewmodel {
namespace {

constexpr uint32_t kDrainPeriodMs = 100;
constexpr uint32_t kHousekeepingPeriodMs = 2000;
constexpr int64_t kHistoryRetrySeconds = 30;
constexpr int64_t kPruneIntervalSeconds = 6 * 3600;
// Changes are written at most this often, and always at shutdown (quit, HOME, SIGTERM), to keep
// SD card writes low. A power loss can lose up to this much read state; messages themselves are
// fetched again from the server's cache on the next start.
constexpr int64_t kSaveIntervalSeconds = 5 * 60;

int64_t now_seconds() {
    return static_cast<int64_t>(std::time(nullptr));
}

}  // namespace

BaseViewModel::BaseViewModel()
    : repository_(std::make_unique<model::Repository>(core::StoragePaths::from_environment())),
      title_subject_("ntfyzero"),
      dark_mode_subject_(false),
      nav_version_subject_(0),
      data_version_subject_(0),
      connection_subject_(static_cast<int32_t>(ConnectionSummary::None)),
      toast_subject_(0),
      quit_requested_subject_(false) {}

BaseViewModel::~BaseViewModel() {
    shutdown();
}

std::vector<std::string> BaseViewModel::start() {
    if (started_) {
        return {};
    }
    started_ = true;
    auto warnings = repository_->load();
    apply_dark_mode(repository_->settings().app.dark_mode);
    repository_->prune(now_seconds());
    last_prune_ = now_seconds();
    last_save_ = now_seconds();
    net_ = std::make_unique<net::NetService>(2);
    drain_timer_ = lv_timer_create(drain_timer_cb, kDrainPeriodMs, this);
    housekeeping_timer_ = lv_timer_create(housekeeping_timer_cb, kHousekeepingPeriodMs, this);
    sync_network();
    return warnings;
}

void BaseViewModel::shutdown() {
    if (!started_) {
        return;
    }
    started_ = false;
    if (drain_timer_) {
        lv_timer_delete(drain_timer_);
        drain_timer_ = nullptr;
    }
    if (housekeeping_timer_) {
        lv_timer_delete(housekeeping_timer_);
        housekeeping_timer_ = nullptr;
    }
    net_.reset();  // stops subscribers and workers
    callbacks_.clear();
    repository_->flush();
}

lv_subject_t* BaseViewModel::title_subject() { return title_subject_.native(); }
lv_subject_t* BaseViewModel::dark_mode_subject() { return dark_mode_subject_.native(); }
lv_subject_t* BaseViewModel::nav_version_subject() { return nav_version_subject_.native(); }
lv_subject_t* BaseViewModel::data_version_subject() { return data_version_subject_.native(); }
lv_subject_t* BaseViewModel::connection_subject() { return connection_subject_.native(); }
lv_subject_t* BaseViewModel::toast_subject() { return toast_subject_.native(); }
lv_subject_t* BaseViewModel::quit_requested_subject() { return quit_requested_subject_.native(); }

bool BaseViewModel::is_dark_mode() const {
    return model_.dark_mode();
}

void BaseViewModel::apply_dark_mode(bool enabled) {
    model_.set_dark_mode(enabled);
    dark_mode_subject_.set(enabled);
}

void BaseViewModel::set_dark_mode(bool enabled) {
    apply_dark_mode(enabled);
    if (repository_->settings().app.dark_mode != enabled) {
        repository_->settings().app.dark_mode = enabled;
        repository_->mark_settings_dirty();
        data_dirty_ = true;
    }
}

void BaseViewModel::toggle_dark_mode() {
    set_dark_mode(!model_.dark_mode());
}

void BaseViewModel::bump_nav() {
    nav_version_subject_.set(nav_version_subject_.value() + 1);
}

void BaseViewModel::navigate(model::NavEntry entry) {
    model_.push(std::move(entry));
    bump_nav();
}

void BaseViewModel::replace(model::NavEntry entry) {
    model_.replace(std::move(entry));
    bump_nav();
}

bool BaseViewModel::back() {
    if (!model_.pop()) {
        return false;
    }
    bump_nav();
    return true;
}

void BaseViewModel::go_home() {
    model_.reset(model::NavEntry{});
    bump_nav();
}

void BaseViewModel::show_message(const std::string& key, const std::string& message_id) {
    model_.set_current_message(key, message_id);
    bump_nav();
}

void BaseViewModel::set_title(const std::string& title) {
    title_subject_.set(title.c_str());
}

void BaseViewModel::notify_data_changed() {
    data_dirty_ = true;
    data_version_subject_.set(data_version_subject_.value() + 1);
}

void BaseViewModel::sync_network() {
    if (!net_) {
        return;
    }
    std::vector<net::ServerSubscription> subscriptions;
    for (const auto& [server, topics] : repository_->stream_topics()) {
        subscriptions.push_back({repository_->server_config(server), topics,
                                 repository_->since_marker(server)});
    }
    net_->set_subscriptions(subscriptions);

    // Forget status for servers that no longer have a connection.
    for (auto it = server_status_.begin(); it != server_status_.end();) {
        const bool wanted = std::any_of(subscriptions.begin(), subscriptions.end(),
                                        [&](const auto& s) { return s.server.url == it->first; });
        it = wanted ? std::next(it) : server_status_.erase(it);
    }
    connection_subject_.set(static_cast<int32_t>(connection_summary()));
    fetch_pending_histories();
}

void BaseViewModel::reconnect(const std::string& server) {
    if (net_) {
        net_->reconnect_now(server);
    }
}

ConnectionSummary BaseViewModel::connection_summary() const {
    if (server_status_.empty()) {
        return repository_->subscriptions().empty() ? ConnectionSummary::None
                                                    : ConnectionSummary::Connecting;
    }
    bool connecting = false;
    for (const auto& [url, status] : server_status_) {
        const auto state = static_cast<net::ConnectionState>(status.state);
        if (state == net::ConnectionState::AuthFailed) {
            return ConnectionSummary::Error;
        }
        if (state != net::ConnectionState::Connected) {
            connecting = true;
        }
    }
    return connecting ? ConnectionSummary::Connecting : ConnectionSummary::Connected;
}

std::optional<std::string> BaseViewModel::open_topic() const {
    const auto& entry = model_.current();
    switch (entry.page) {
        case model::AppPage::Messages:
        case model::AppPage::MessageDetail:
        case model::AppPage::MessageActions:
        case model::AppPage::AttachmentView:
            return entry.topic_key;
        default:
            return std::nullopt;
    }
}

void BaseViewModel::fetch_pending_histories() {
    if (!net_) {
        return;
    }
    const auto now = now_seconds();
    for (const auto& sub : repository_->subscriptions()) {
        if (sub.history_fetched) {
            continue;
        }
        const auto key = model::topic_key(sub.server, sub.topic);
        auto& fetch = history_fetches_[key];
        if (fetch.request_id != 0) {
            continue;  // in flight
        }
        if (fetch.failed_at != 0 && now - fetch.failed_at < kHistoryRetrySeconds) {
            continue;
        }
        fetch.started_at = now;
        fetch.request_id = net_->poll(repository_->server_config(sub.server), sub.topic, "all");
        history_requests_[fetch.request_id] = key;
    }
}

void BaseViewModel::check_auth(const core::ServerConfig& server,
                               const std::string& topic,
                               ResultFn done) {
    if (net_) {
        callbacks_[net_->check_auth(server, topic)] = std::move(done);
    }
}

void BaseViewModel::publish(const core::ServerConfig& server,
                            const net::PublishRequest& request,
                            ResultFn done) {
    if (net_) {
        callbacks_[net_->publish(server, request)] = std::move(done);
    }
}

void BaseViewModel::run_http_action(const core::Action& action, ResultFn done) {
    if (net_) {
        callbacks_[net_->run_http_action(action)] = std::move(done);
    }
}

void BaseViewModel::download(const core::ServerConfig& server,
                             const std::string& url,
                             const std::string& path,
                             int64_t max_bytes,
                             ResultFn done) {
    if (!net_) {
        return;
    }
    downloads_.insert(path);
    callbacks_[net_->download(server, url, path, max_bytes)] =
        [this, path, done = std::move(done)](const net::NetEvent& result) {
            downloads_.erase(path);
            if (done) {
                done(result);
            }
        };
}

void BaseViewModel::toast(const std::string& text, ToastKind kind, uint32_t duration_ms) {
    toasts_.push_back({text, kind, duration_ms});
    toast_subject_.set(toast_subject_.value() + 1);
}

void BaseViewModel::busy_toast(const std::string& text, uint32_t timeout_ms) {
    toasts_.push_back({text, ToastKind::Default, timeout_ms, true});
    toast_subject_.set(toast_subject_.value() + 1);
}

std::optional<ToastRequest> BaseViewModel::take_toast() {
    if (toasts_.empty()) {
        return std::nullopt;
    }
    auto request = std::move(toasts_.front());
    toasts_.pop_front();
    return request;
}

void BaseViewModel::request_quit() {
    quit_requested_subject_.set(true);
}

void BaseViewModel::drain_timer_cb(lv_timer_t* timer) {
    if (auto* self = static_cast<BaseViewModel*>(lv_timer_get_user_data(timer))) {
        self->drain();
    }
}

void BaseViewModel::housekeeping_timer_cb(lv_timer_t* timer) {
    if (auto* self = static_cast<BaseViewModel*>(lv_timer_get_user_data(timer))) {
        self->housekeeping();
    }
}

void BaseViewModel::drain() {
    if (!net_) {
        return;
    }
    auto events = net_->drain();
    if (events.empty()) {
        return;
    }
    bool data_changed = false;
    bool resync = false;
    std::vector<model::NewMessage> fresh;
    for (auto& event : events) {
        switch (event.kind) {
            case net::NetEventKind::Connection: {
                auto& status = server_status_[event.server];
                status.state = static_cast<int>(event.state);
                status.error = event.error;
                status.retry_in_seconds = event.retry_in_seconds;
                if (event.state == net::ConnectionState::Idle) {
                    server_status_.erase(event.server);
                }
                data_changed = true;
                break;
            }
            case net::NetEventKind::Event: {
                auto added = repository_->apply_events(event.server, {event.event}, false);
                fresh.insert(fresh.end(), added.begin(), added.end());
                data_changed = true;
                break;
            }
            case net::NetEventKind::PollDone: {
                const auto it = history_requests_.find(event.request_id);
                if (it == history_requests_.end()) {
                    break;
                }
                const auto key = it->second;
                history_requests_.erase(it);
                auto& fetch = history_fetches_[key];
                fetch.request_id = 0;
                if (event.ok) {
                    repository_->apply_events(event.server, event.events, true);
                    repository_->mark_history_fetched(key, fetch.started_at);
                    history_fetches_.erase(key);
                    resync = true;
                    data_changed = true;
                } else {
                    fetch.failed_at = now_seconds();
                    const auto* sub = repository_->find_subscription(key);
                    toast("History for " + (sub ? sub->label() : key) + ": " + event.error,
                          ToastKind::Error, 4000);
                }
                break;
            }
            default: {
                const auto it = callbacks_.find(event.request_id);
                if (it != callbacks_.end()) {
                    auto callback = std::move(it->second);
                    callbacks_.erase(it);
                    if (callback) {
                        callback(event);
                    }
                }
                break;
            }
        }
    }
    connection_subject_.set(static_cast<int32_t>(connection_summary()));
    if (resync) {
        sync_network();
    }
    if (data_changed) {
        notify_data_changed();
    }
    if (!fresh.empty() && alert_sink_) {
        alert_sink_->on_new_messages(fresh);
    }
}

void BaseViewModel::housekeeping() {
    const auto now = now_seconds();
    if (now - last_prune_ > kPruneIntervalSeconds) {
        repository_->prune(now);
        last_prune_ = now;
        notify_data_changed();
    }
    fetch_pending_histories();
    if (data_dirty_ && now - last_save_ >= kSaveIntervalSeconds) {
        data_dirty_ = false;
        last_save_ = now;
        for (const auto& error : repository_->flush()) {
            toast("Save failed: " + error, ToastKind::Error, 4000);
        }
    }
}

}  // namespace viewmodel
