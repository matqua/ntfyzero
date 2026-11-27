// SPDX-License-Identifier: MIT
// Owns the per-server subscribers and a small worker pool for short requests. All methods are
// called from one thread (the UI thread); results arrive through drain().

#pragma once

#include "net_events.h"
#include "subscriber.h"
#include "types.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace net {

struct ServerSubscription {
    core::ServerConfig server;
    std::vector<std::string> topics;  // sorted, unique
    std::string since;                // used only when the connection is (re)created
};

struct PublishRequest {
    std::string topic;
    std::string message;
    std::string title;
    int priority{3};
    std::vector<std::string> tags;
};

class NetService {
public:
    explicit NetService(size_t worker_count = 2);
    ~NetService();

    NetService(const NetService&) = delete;
    NetService& operator=(const NetService&) = delete;

    // Starts, restarts or stops one connection per server. A connection is restarted only when
    // its topic set or server settings (URL, credentials, TLS) change.
    void set_subscriptions(const std::vector<ServerSubscription>& subscriptions);
    void force_reconnect(const std::string& server);
    // Connects a server again at once, including after a login failure.
    void reconnect_now(const std::string& server);
    void stop_all();

    // Short requests. Each returns a request ID echoed in the result event.
    uint64_t poll(const core::ServerConfig& server, const std::string& topic, const std::string& since);
    uint64_t publish(const core::ServerConfig& server, const PublishRequest& request);
    uint64_t check_auth(const core::ServerConfig& server, const std::string& topic);
    // Runs an ntfy "http" action. Credentials are not sent: the action URL may be any host.
    uint64_t run_http_action(const core::Action& action);
    // Downloads url to path (via path.part), aborting above max_bytes. Credentials are sent only
    // when the URL belongs to the server.
    uint64_t download(const core::ServerConfig& server,
                      const std::string& url,
                      const std::string& path,
                      int64_t max_bytes);

    std::vector<NetEvent> drain() { return queue_.drain(); }
    NetEventQueue& queue() { return queue_; }

private:
    uint64_t submit(std::function<void(uint64_t)> job);
    void worker_loop();

    NetEventQueue queue_;
    std::map<std::string, std::unique_ptr<ServerSubscriber>> subscribers_;

    std::mutex jobs_mutex_;
    std::condition_variable jobs_cv_;
    std::deque<std::pair<uint64_t, std::function<void(uint64_t)>>> jobs_;
    bool stopping_{false};
    std::vector<std::thread> workers_;
    std::atomic<uint64_t> next_id_{1};
};

// Whether two server configs would produce the same connection.
bool same_connection_settings(const core::ServerConfig& a, const core::ServerConfig& b);

}  // namespace net
