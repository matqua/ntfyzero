// SPDX-License-Identifier: MIT

#include "repository.h"

#include "attachments.h"
#include "util.h"

#include <algorithm>
#include <chrono>
#include <set>

namespace model {

std::string topic_key(const std::string& server, const std::string& topic) {
    return server + " " + topic;
}

Repository::Repository(core::StoragePaths paths) : storage_(std::move(paths)) {}

std::vector<std::string> Repository::load() {
    std::vector<std::string> warnings;
    std::string error;
    const auto settings_status = storage_.load_settings(settings_, error);
    settings_found_ = settings_status != core::LoadStatus::Missing;
    if (settings_status == core::LoadStatus::Invalid) {
        warnings.push_back("settings.json: " + error);
    }
    error.clear();
    if (storage_.load_servers(servers_, error) == core::LoadStatus::Invalid) {
        warnings.push_back("servers.json: " + error);
    }
    error.clear();
    if (storage_.load_subscriptions(subscriptions_, error) == core::LoadStatus::Invalid) {
        warnings.push_back("subscriptions.json: " + error);
    }

    // Normalise and de-duplicate what was loaded.
    std::vector<core::ServerConfig> servers;
    for (auto server : servers_) {
        server.url = core::normalize_server_url(server.url);
        if (!server.url.empty()) {
            const bool duplicate = std::any_of(servers.begin(), servers.end(), [&](const auto& s) {
                return s.url == server.url;
            });
            if (!duplicate) {
                servers.push_back(server);
            }
        }
    }
    servers_ = std::move(servers);
    const auto default_server = core::normalize_server_url(settings_.app.default_server);
    settings_.app.default_server = default_server.empty() ? "https://ntfy.sh" : default_server;
    ensure_server(settings_.app.default_server);

    std::vector<core::Subscription> subscriptions;
    std::set<std::string> keys;
    for (auto sub : subscriptions_) {
        sub.server = core::normalize_server_url(sub.server);
        if (sub.server.empty() || !core::is_valid_topic(sub.topic)) {
            continue;
        }
        if (!keys.insert(topic_key(sub.server, sub.topic)).second) {
            continue;
        }
        ensure_server(sub.server);
        subscriptions.push_back(std::move(sub));
    }
    subscriptions_ = std::move(subscriptions);

    for (const auto& sub : subscriptions_) {
        const auto key = topic_key(sub.server, sub.topic);
        auto& history = histories_[key];
        error.clear();
        if (storage_.load_history(sub.server, sub.topic, history, error) ==
            core::LoadStatus::Invalid) {
            warnings.push_back("history for " + sub.topic + ": " + error);
        }
    }
    servers_dirty_ = false;
    return warnings;
}

const core::ServerConfig* Repository::find_server(const std::string& url) const {
    for (const auto& server : servers_) {
        if (server.url == url) {
            return &server;
        }
    }
    return nullptr;
}

core::ServerConfig Repository::server_config(const std::string& url) const {
    if (const auto* server = find_server(url)) {
        return *server;
    }
    core::ServerConfig server;
    server.url = url;
    return server;
}

void Repository::ensure_server(const std::string& url) {
    if (url.empty() || find_server(url)) {
        return;
    }
    core::ServerConfig server;
    server.url = url;
    servers_.push_back(server);
    servers_dirty_ = true;
}

bool Repository::save_server(const core::ServerConfig& input,
                             const std::string& old_url,
                             std::string& error) {
    core::ServerConfig server = input;
    server.url = core::normalize_server_url(server.url);
    if (server.url.empty()) {
        error = "Enter a valid http or https URL";
        return false;
    }
    if (server.url != old_url && find_server(server.url)) {
        error = "That server is already configured";
        return false;
    }
    if (!old_url.empty() && old_url != server.url) {
        // Rename: move subscriptions and their histories to the new URL.
        for (auto& sub : subscriptions_) {
            if (sub.server != old_url) {
                continue;
            }
            const auto old_key = topic_key(old_url, sub.topic);
            const auto new_key = topic_key(server.url, sub.topic);
            auto node = histories_.extract(old_key);
            storage_.remove_history(old_url, sub.topic);
            if (!node.empty()) {
                node.key() = new_key;
                histories_.insert(std::move(node));
            }
            dirty_histories_.insert(new_key);
            sub.server = server.url;
            sub.last_id.clear();  // IDs from another server are meaningless
        }
        subscriptions_dirty_ = true;
        if (settings_.app.default_server == old_url) {
            settings_.app.default_server = server.url;
            settings_dirty_ = true;
        }
    }
    const auto& match_url = old_url.empty() ? server.url : old_url;
    auto it = std::find_if(servers_.begin(), servers_.end(), [&](const auto& s) {
        return s.url == match_url;
    });
    if (it == servers_.end()) {
        servers_.push_back(server);
    } else {
        *it = server;
    }
    servers_dirty_ = true;
    return true;
}

bool Repository::server_in_use(const std::string& url) const {
    return std::any_of(subscriptions_.begin(), subscriptions_.end(), [&](const auto& sub) {
        return sub.server == url;
    });
}

std::vector<std::string> Repository::server_topics(const std::string& url) const {
    std::vector<std::string> topics;
    for (const auto& sub : subscriptions_) {
        if (sub.server == url) {
            topics.push_back(sub.topic);
        }
    }
    return topics;
}

bool Repository::set_default_server(const std::string& url) {
    if (!find_server(url)) {
        return false;
    }
    if (settings_.app.default_server != url) {
        settings_.app.default_server = url;
        settings_dirty_ = true;
    }
    return true;
}

bool Repository::remove_server(const std::string& url, std::string& error) {
    if (server_in_use(url)) {
        error = "Remove its topics first";
        return false;
    }
    if (url == settings_.app.default_server) {
        error = "This is the default server";
        return false;
    }
    servers_.erase(std::remove_if(servers_.begin(), servers_.end(),
                                  [&](const auto& s) { return s.url == url; }),
                   servers_.end());
    servers_dirty_ = true;
    return true;
}

const core::Subscription* Repository::find_subscription(const std::string& key) const {
    for (const auto& sub : subscriptions_) {
        if (topic_key(sub.server, sub.topic) == key) {
            return &sub;
        }
    }
    return nullptr;
}

core::Subscription* Repository::find_subscription_mut(const std::string& key) {
    return const_cast<core::Subscription*>(find_subscription(key));
}

std::string Repository::add_subscription(const std::string& server_input,
                                         const std::string& topic_input,
                                         const std::string& display_name,
                                         std::string& error) {
    const auto server = core::normalize_server_url(server_input);
    const auto topic = core::trim(topic_input);
    if (server.empty()) {
        error = "Enter a valid server URL";
        return {};
    }
    if (!core::is_valid_topic(topic)) {
        error = "Topic: 1-64 of A-Z a-z 0-9 _ -";
        return {};
    }
    const auto key = topic_key(server, topic);
    if (find_subscription(key)) {
        error = "Already subscribed";
        return {};
    }
    const auto per_server = std::count_if(subscriptions_.begin(), subscriptions_.end(),
                                          [&](const auto& s) { return s.server == server; });
    if (per_server >= 150) {
        error = "At most 150 topics per server";
        return {};
    }
    ensure_server(server);
    core::Subscription sub;
    sub.server = server;
    sub.topic = topic;
    sub.display_name = core::trim(display_name);
    subscriptions_.push_back(sub);
    histories_[key] = core::TopicHistory{};
    subscriptions_dirty_ = true;
    return key;
}

std::string Repository::update_subscription(const std::string& key,
                                            const std::string& server_input,
                                            const std::string& topic_input,
                                            const std::string& display_name,
                                            std::string& error) {
    auto* sub = find_subscription_mut(key);
    if (!sub) {
        error = "Topic no longer exists";
        return {};
    }
    const auto server = core::normalize_server_url(server_input);
    const auto topic = core::trim(topic_input);
    if (server == sub->server && topic == sub->topic) {
        sub->display_name = core::trim(display_name);
        subscriptions_dirty_ = true;
        return key;
    }
    // Server or topic changed: replace the subscription in place, keeping its position and
    // alert settings, with a fresh history.
    const auto overrides = sub->alerts;
    const auto index = static_cast<size_t>(sub - subscriptions_.data());
    const auto new_key = add_subscription(server, topic, display_name, error);
    if (new_key.empty()) {
        return {};
    }
    auto added = subscriptions_.back();
    added.alerts = overrides;
    subscriptions_.pop_back();
    remove_subscription(key);
    subscriptions_.insert(subscriptions_.begin() + static_cast<long>(std::min(index, subscriptions_.size())),
                          added);
    subscriptions_dirty_ = true;
    return new_key;
}

void Repository::remove_subscription(const std::string& key) {
    const auto* sub = find_subscription(key);
    if (!sub) {
        return;
    }
    storage_.remove_history(sub->server, sub->topic);
    histories_.erase(key);
    dirty_histories_.erase(key);
    subscriptions_.erase(subscriptions_.begin() + (sub - subscriptions_.data()));
    subscriptions_dirty_ = true;
}

void Repository::move_subscription(const std::string& key, int delta) {
    const auto* sub = find_subscription(key);
    if (!sub) {
        return;
    }
    const long index = sub - subscriptions_.data();
    const long target = std::clamp<long>(index + delta, 0, static_cast<long>(subscriptions_.size()) - 1);
    if (target == index) {
        return;
    }
    auto moved = subscriptions_[static_cast<size_t>(index)];
    subscriptions_.erase(subscriptions_.begin() + index);
    subscriptions_.insert(subscriptions_.begin() + target, moved);
    subscriptions_dirty_ = true;
}

void Repository::set_alert_overrides(const std::string& key,
                                     const core::TopicAlertOverrides& overrides) {
    if (auto* sub = find_subscription_mut(key)) {
        sub->alerts = overrides;
        subscriptions_dirty_ = true;
    }
}

core::TopicHistory* Repository::history(const std::string& key) {
    const auto it = histories_.find(key);
    return it == histories_.end() ? nullptr : &it->second;
}

const core::TopicHistory* Repository::history(const std::string& key) const {
    const auto it = histories_.find(key);
    return it == histories_.end() ? nullptr : &it->second;
}

size_t Repository::unread_count(const std::string& key) const {
    const auto* h = history(key);
    return h ? h->unread_count() : 0;
}

size_t Repository::total_unread() const {
    size_t total = 0;
    for (const auto& [key, h] : histories_) {
        total += h.unread_count();
    }
    return total;
}

std::vector<InboxEntry> Repository::inbox(size_t limit) const {
    std::vector<InboxEntry> entries;
    for (const auto& [key, h] : histories_) {
        for (const auto& m : h.messages()) {
            if (!m.deleted) {
                entries.push_back({key, &m});
            }
        }
    }
    std::stable_sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return a.message->time > b.message->time;
    });
    if (entries.size() > limit) {
        entries.resize(limit);
    }
    return entries;
}

bool Repository::mark_read(const std::string& key, const std::string& message_id) {
    auto* h = history(key);
    if (h && h->mark_read(message_id)) {
        dirty_histories_.insert(key);
        return true;
    }
    return false;
}

size_t Repository::mark_all_read(const std::string& key) {
    size_t changed = 0;
    for (auto& [k, h] : histories_) {
        if (!key.empty() && k != key) {
            continue;
        }
        const auto n = h.mark_all_read();
        if (n) {
            dirty_histories_.insert(k);
            changed += n;
        }
    }
    return changed;
}

bool Repository::delete_message(const std::string& key, const std::string& message_id) {
    auto* h = history(key);
    if (h && h->remove(message_id)) {
        dirty_histories_.insert(key);
        return true;
    }
    return false;
}

size_t Repository::clear_topic(const std::string& key) {
    size_t changed = 0;
    for (auto& [k, h] : histories_) {
        if (!key.empty() && k != key) {
            continue;
        }
        const auto n = h.clear();
        if (n) {
            dirty_histories_.insert(k);
            changed += n;
        }
    }
    return changed;
}

std::vector<NewMessage> Repository::apply_events(const std::string& server,
                                                 const std::vector<core::Message>& events,
                                                 bool replay) {
    std::vector<NewMessage> fresh;
    for (const auto& event : events) {
        const auto key = topic_key(server, event.topic);
        auto* sub = find_subscription_mut(key);
        auto* h = history(key);
        if (!sub || !h) {
            continue;  // not (or no longer) subscribed
        }
        const auto result = h->apply(event);
        if (result.kind != core::ApplyKind::Ignored && result.kind != core::ApplyKind::Duplicate) {
            dirty_histories_.insert(key);
        }
        if (core::is_persisted_event(event.event) && event.time >= sub->last_time) {
            sub->last_id = event.id;
            sub->last_time = event.time;
            subscriptions_dirty_ = true;
        }
        if (!replay && result.is_new_message()) {
            fresh.push_back({key, event});
        }
    }
    return fresh;
}

void Repository::mark_history_fetched(const std::string& key, core::UnixTime started_at) {
    auto* sub = find_subscription_mut(key);
    if (!sub) {
        return;
    }
    sub->history_fetched = true;
    if (sub->last_id.empty() && sub->last_time < started_at) {
        sub->last_time = started_at;
    }
    subscriptions_dirty_ = true;
}

std::string Repository::since_marker(const std::string& server) const {
    // ntfy resolves a since= message ID to its position in the server-wide cache, so the newest
    // ID seen on any of the server's topics covers all of them. Older positions only cause
    // duplicates, which the histories discard.
    const core::Subscription* newest_with_id = nullptr;
    core::UnixTime newest_time = 0;
    for (const auto& sub : subscriptions_) {
        if (sub.server != server || !sub.history_fetched) {
            continue;
        }
        newest_time = std::max(newest_time, sub.last_time);
        if (!sub.last_id.empty() &&
            (!newest_with_id || sub.last_time >= newest_with_id->last_time)) {
            newest_with_id = &sub;
        }
    }
    if (newest_with_id) {
        return newest_with_id->last_id;
    }
    if (newest_time > 0) {
        return std::to_string(newest_time);
    }
    return {};
}

std::map<std::string, std::vector<std::string>> Repository::stream_topics() const {
    std::map<std::string, std::vector<std::string>> out;
    for (const auto& sub : subscriptions_) {
        if (sub.history_fetched) {
            out[sub.server].push_back(sub.topic);
        }
    }
    for (auto& [server, topics] : out) {
        std::sort(topics.begin(), topics.end());
    }
    return out;
}

void Repository::prune(core::UnixTime now) {
    const auto max_age = static_cast<int64_t>(settings_.app.retention_days) * 86400;
    const auto max_live = static_cast<size_t>(settings_.app.max_messages_per_topic);
    for (auto& [key, h] : histories_) {
        if (h.prune(now, max_age, max_live) > 0) {
            dirty_histories_.insert(key);
        }
    }
    prune_attachments();
}

std::filesystem::path Repository::attachment_path(const std::string& key,
                                                  const std::string& message_id) const {
    return paths().attachments_dir() / core::attachment_file_name(key, message_id);
}

size_t Repository::prune_attachments() {
    namespace fs = std::filesystem;
    std::set<std::string> keep;
    for (const auto& [key, h] : histories_) {
        for (const auto& m : h.messages()) {
            if (!m.deleted && m.attachment) {
                keep.insert(core::attachment_file_name(key, m.id));
            }
        }
    }
    std::error_code ec;
    fs::directory_iterator it(paths().attachments_dir(), ec);
    if (ec) {
        return 0;  // no attachments yet
    }
    std::vector<fs::path> remove;
    for (const auto& entry : it) {
        const auto name = entry.path().filename().string();
        const auto dot = name.find('.');
        const auto stem = name.substr(0, dot);
        if (dot == std::string::npos) {
            if (keep.count(stem) == 0) {
                remove.push_back(entry.path());
            }
            continue;
        }
        // Partial downloads (".part") may belong to a running download: keep recent ones.
        const auto written = fs::last_write_time(entry.path(), ec);
        if (ec) {
            continue;
        }
        const auto age = fs::file_time_type::clock::now() - written;
        if (keep.count(stem) == 0 || age > std::chrono::hours(1)) {
            remove.push_back(entry.path());
        }
    }
    size_t removed = 0;
    for (const auto& path : remove) {
        if (fs::remove(path, ec)) {
            ++removed;
        }
    }
    return removed;
}

std::vector<std::string> Repository::flush() {
    std::vector<std::string> errors;
    std::string error;
    if (settings_dirty_) {
        if (storage_.save_settings(settings_, error)) {
            settings_dirty_ = false;
        } else {
            errors.push_back(error);
        }
    }
    if (servers_dirty_) {
        error.clear();
        if (storage_.save_servers(servers_, error)) {
            servers_dirty_ = false;
        } else {
            errors.push_back(error);
        }
    }
    if (subscriptions_dirty_) {
        error.clear();
        if (storage_.save_subscriptions(subscriptions_, error)) {
            subscriptions_dirty_ = false;
        } else {
            errors.push_back(error);
        }
    }
    for (auto it = dirty_histories_.begin(); it != dirty_histories_.end();) {
        const auto* sub = find_subscription(*it);
        const auto* h = history(*it);
        if (!sub || !h) {
            it = dirty_histories_.erase(it);
            continue;
        }
        error.clear();
        if (storage_.save_history(sub->server, sub->topic, *h, error)) {
            it = dirty_histories_.erase(it);
        } else {
            errors.push_back(error);
            ++it;
        }
    }
    return errors;
}

}  // namespace model
