// SPDX-License-Identifier: MIT
// One streaming connection per server covering all its topics, with automatic reconnect.

#pragma once

#include "net_events.h"
#include "types.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace net {

// Retry delays after consecutive failures (seconds), as in the reference Android client.
extern const int kRetryDelaysSeconds[8];
int retry_delay_seconds(int attempt);

// Builds <base>/<t1>,<t2>/json?since=<marker>[&poll=1].
std::string subscribe_url(const std::string& base,
                          const std::vector<std::string>& topics,
                          const std::string& since,
                          bool poll);

class ServerSubscriber {
public:
    // since: a message ID, a Unix time, "all", or empty for live messages only. After each
    // persisted event the subscriber advances its own marker to that event's ID, so reconnects
    // catch up without the caller's help.
    ServerSubscriber(core::ServerConfig server,
                     std::vector<std::string> topics,
                     std::string since,
                     NetEventQueue& queue);
    ~ServerSubscriber();

    ServerSubscriber(const ServerSubscriber&) = delete;
    ServerSubscriber& operator=(const ServerSubscriber&) = delete;

    void start();
    void stop();  // blocks until the worker thread exits

    // Drops the current connection as if the network failed (for tests and the CLI).
    void force_reconnect();
    // Connects again at once: drops the current connection, or ends a retry wait or a stop
    // after a login failure.
    void reconnect_now();

    const core::ServerConfig& server() const { return server_; }
    const std::vector<std::string>& topics() const { return topics_; }

private:
    void run();
    void post_state(ConnectionState state, const std::string& error = {}, int retry_in = 0);
    bool wait_or_stop(int seconds);
    std::string current_since();

    core::ServerConfig server_;
    std::vector<std::string> topics_;
    NetEventQueue& queue_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::string since_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> drop_{false};
    std::atomic<bool> retry_now_{false};
    std::thread thread_;
};

}  // namespace net
