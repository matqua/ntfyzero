// SPDX-License-Identifier: MIT
// Application data: settings, servers, subscriptions and message histories, with persistence.
// Pure C++ (no LVGL): the view model drives it from the UI thread.

#pragma once

#include "storage.h"
#include "topic_history.h"
#include "types.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace model {

// "<server> <topic>". A space cannot occur in a normalised server URL.
std::string topic_key(const std::string& server, const std::string& topic);

struct NewMessage {
    std::string key;
    core::Message message;
};

struct InboxEntry {
    std::string key;
    const core::Message* message;
};

class Repository {
public:
    explicit Repository(core::StoragePaths paths);

    // Loads every file. Problems are returned as human-readable warnings; defaults are used.
    std::vector<std::string> load();

    const core::StoragePaths& paths() const { return storage_.paths(); }

    // Settings.
    core::Settings& settings() { return settings_; }
    const core::Settings& settings() const { return settings_; }
    void mark_settings_dirty() { settings_dirty_ = true; }
    // False when settings.json did not exist at load time (first run).
    bool settings_found() const { return settings_found_; }

    // Servers. A server entry exists for every subscription's server.
    const std::vector<core::ServerConfig>& servers() const { return servers_; }
    const core::ServerConfig* find_server(const std::string& url) const;
    core::ServerConfig server_config(const std::string& url) const;  // defaults when unknown
    // Adds or replaces by URL. old_url renames an existing server (and its subscriptions).
    bool save_server(const core::ServerConfig& server, const std::string& old_url, std::string& error);
    bool remove_server(const std::string& url, std::string& error);
    bool server_in_use(const std::string& url) const;
    // Topics subscribed on a server, in display order.
    std::vector<std::string> server_topics(const std::string& url) const;
    // The server preselected for new topics. False when url is not a configured server.
    bool set_default_server(const std::string& url);

    // Subscriptions, in display order.
    const std::vector<core::Subscription>& subscriptions() const { return subscriptions_; }
    const core::Subscription* find_subscription(const std::string& key) const;
    // Adds a subscription (creating the server entry if needed). Returns the key, or empty with
    // an error.
    std::string add_subscription(const std::string& server,
                                 const std::string& topic,
                                 const std::string& display_name,
                                 std::string& error);
    // Changes server/topic/display name. A server or topic change starts a fresh history.
    std::string update_subscription(const std::string& key,
                                    const std::string& server,
                                    const std::string& topic,
                                    const std::string& display_name,
                                    std::string& error);
    void remove_subscription(const std::string& key);
    void move_subscription(const std::string& key, int delta);
    void set_alert_overrides(const std::string& key, const core::TopicAlertOverrides& overrides);

    // Histories.
    core::TopicHistory* history(const std::string& key);
    const core::TopicHistory* history(const std::string& key) const;
    size_t unread_count(const std::string& key) const;
    size_t total_unread() const;
    // Newest first across all topics, at most limit entries.
    std::vector<InboxEntry> inbox(size_t limit) const;

    // Local edits. key may be empty for "all topics" where noted.
    bool mark_read(const std::string& key, const std::string& message_id);
    size_t mark_all_read(const std::string& key);  // empty key: every topic
    bool delete_message(const std::string& key, const std::string& message_id);
    size_t clear_topic(const std::string& key);      // empty key: every topic

    // Network results. Returns the messages that are new and live (candidates for alerts).
    // replay marks first-subscribe history: it is stored but never returned.
    std::vector<NewMessage> apply_events(const std::string& server,
                                         const std::vector<core::Message>& events,
                                         bool replay);
    // Records that the first-subscribe history fetch for key finished. started_at is used as the
    // since= marker when the topic has no messages yet.
    void mark_history_fetched(const std::string& key, core::UnixTime started_at);

    // since= marker for a server's stream: the newest last_id among its fetched subscriptions,
    // else the newest last_time as a Unix time, else empty.
    std::string since_marker(const std::string& server) const;
    // Fetched topics per server, sorted.
    std::map<std::string, std::vector<std::string>> stream_topics() const;

    // Applies retention (age and count) to every history, then prunes attachment files.
    void prune(core::UnixTime now);

    // Where a message's downloaded attachment is stored.
    std::filesystem::path attachment_path(const std::string& key, const std::string& message_id) const;
    // Removes downloaded attachments whose message is gone, and partial downloads older than an
    // hour. Returns the number of files removed.
    size_t prune_attachments();

    // Writes dirty files. Returns errors, if any.
    std::vector<std::string> flush();

private:
    core::Subscription* find_subscription_mut(const std::string& key);
    void ensure_server(const std::string& url);

    core::Storage storage_;
    core::Settings settings_;
    std::vector<core::ServerConfig> servers_;
    std::vector<core::Subscription> subscriptions_;
    std::map<std::string, core::TopicHistory> histories_;

    bool settings_found_{false};
    bool settings_dirty_{false};
    bool servers_dirty_{false};
    bool subscriptions_dirty_{false};
    std::set<std::string> dirty_histories_;
};

}  // namespace model
