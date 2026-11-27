/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_model.h"
#include "repository.h"
#include "subjects.h"

#include "lvgl.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace net {
class NetService;
struct NetEvent;
struct PublishRequest;
enum class ConnectionState;
}  // namespace net

namespace viewmodel {

// Aggregate connection state shown in the title bar.
enum class ConnectionSummary : int32_t {
    None = 0,     // no subscriptions
    Connected,    // every server connected
    Connecting,   // at least one connecting or retrying
    Error,        // at least one with an authentication error
};

struct ServerStatus {
    int state{0};  // net::ConnectionState
    std::string error;
    int retry_in_seconds{0};
};

enum class ToastKind : int { Default = 0, Success, Warning, Error };

struct ToastRequest {
    std::string text;
    ToastKind kind{ToastKind::Default};
    uint32_t duration_ms{0};
    bool busy{false};  // progress text: the next toast replaces it at once
};

// Implemented by the app shell's alert service.
class AlertSink {
public:
    virtual ~AlertSink() = default;
    // Messages that arrived live (never replayed history).
    virtual void on_new_messages(const std::vector<model::NewMessage>& messages) = 0;
    // Plays a tone once at a volume (settings previews).
    virtual void preview_tone(const std::string& tone, int volume) = 0;
    // Runs a sample alert with a topic's effective settings ("" = global settings),
    // ignoring mute, quiet hours and the open view.
    virtual void test_alert(const std::string& topic_key, int priority) = 0;
};

class BaseViewModel {
public:
    using ResultFn = std::function<void(const net::NetEvent&)>;

    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    // Loads data, starts networking and timers. Returns load warnings.
    std::vector<std::string> start();
    // Flushes data and stops networking.
    void shutdown();

    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* nav_version_subject();
    lv_subject_t* data_version_subject();
    lv_subject_t* connection_subject();
    lv_subject_t* toast_subject();
    lv_subject_t* quit_requested_subject();

    // Theme.
    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    // Navigation. Every change rebuilds the current screen (deferred).
    const model::NavEntry& nav() const { return model_.current(); }
    model::AppPage current_page() const { return model_.current_page(); }
    size_t nav_depth() const { return model_.depth(); }
    void navigate(model::NavEntry entry);
    void replace(model::NavEntry entry);
    bool back();
    void go_home();
    void show_message(const std::string& key, const std::string& message_id);
    void set_title(const std::string& title);
    // Stores the current page's selected list row (no rebuild).
    void remember_selection(const std::string& id) { model_.set_current_selection(id); }

    // Data.
    model::Repository& repo() { return *repository_; }
    // Call after any repository edit: refreshes bound screens and schedules a save.
    void notify_data_changed();
    // Call after subscription or server changes: reconnects as needed.
    void sync_network();
    // Restarts a server's connection now (e.g. after a login failure that settings did not fix).
    void reconnect(const std::string& server);
    // Applies retention at the next housekeeping tick (after a retention setting changed).
    void request_prune() { last_prune_ = 0; }
    const std::map<std::string, ServerStatus>& server_status() const { return server_status_; }
    ConnectionSummary connection_summary() const;
    // Topic whose list or detail is on screen ("" = all topics; nullopt = none).
    std::optional<std::string> open_topic() const;

    // Requests. The callback runs on the UI thread; it must check its own lifetime.
    void check_auth(const core::ServerConfig& server, const std::string& topic, ResultFn done);
    void publish(const core::ServerConfig& server, const net::PublishRequest& request, ResultFn done);
    void run_http_action(const core::Action& action, ResultFn done);
    void download(const core::ServerConfig& server,
                  const std::string& url,
                  const std::string& path,
                  int64_t max_bytes,
                  ResultFn done);
    // True while a download to path is running.
    bool download_in_progress(const std::string& path) const { return downloads_.count(path) > 0; }

    // Toasts are queued here and shown by the app shell.
    void toast(const std::string& text, ToastKind kind = ToastKind::Default, uint32_t duration_ms = 0);
    // Progress text ("Sending...") shown until the next toast or timeout_ms.
    void busy_toast(const std::string& text, uint32_t timeout_ms = 20000);
    std::optional<ToastRequest> take_toast();

    // The alert service; null when none is attached.
    void set_alert_sink(AlertSink* sink) { alert_sink_ = sink; }
    AlertSink* alerts() const { return alert_sink_; }

    void request_quit();

private:
    static void drain_timer_cb(lv_timer_t* timer);
    static void housekeeping_timer_cb(lv_timer_t* timer);
    void drain();
    void housekeeping();
    void fetch_pending_histories();
    void bump_nav();
    void apply_dark_mode(bool enabled);

    model::BaseModel model_;
    std::unique_ptr<model::Repository> repository_;
    std::unique_ptr<net::NetService> net_;

    reactive::StringSubject<96> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject nav_version_subject_;
    reactive::IntSubject data_version_subject_;
    reactive::IntSubject connection_subject_;
    reactive::IntSubject toast_subject_;
    reactive::BoolSubject quit_requested_subject_;

    lv_timer_t* drain_timer_{nullptr};
    lv_timer_t* housekeeping_timer_{nullptr};
    std::map<std::string, ServerStatus> server_status_;
    std::map<uint64_t, ResultFn> callbacks_;
    struct HistoryFetch {
        uint64_t request_id{0};
        int64_t started_at{0};
        int64_t failed_at{0};
    };
    std::map<std::string, HistoryFetch> history_fetches_;
    std::map<uint64_t, std::string> history_requests_;
    std::set<std::string> downloads_;
    std::deque<ToastRequest> toasts_;
    AlertSink* alert_sink_{nullptr};
    bool data_dirty_{false};
    int64_t last_prune_{0};
    int64_t last_save_{0};
    bool started_{false};
};

}  // namespace viewmodel
