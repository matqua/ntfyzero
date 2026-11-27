// SPDX-License-Identifier: MIT
// Results posted by network threads. The UI thread drains them; network threads never touch LVGL.

#pragma once

#include "types.h"

#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace net {

enum class ConnectionState {
    Idle,          // no topics for this server
    Connecting,
    Connected,     // the stream's "open" frame arrived
    Retrying,      // waiting before the next attempt
    AuthFailed,    // 401/403: not retried until settings change
};

const char* connection_state_name(ConnectionState state);

enum class NetEventKind {
    Connection,  // server, state, error, retry_in_seconds
    Event,       // server, event (a persisted ntfy event from the stream)
    PollDone,    // request_id, server, topic, events, ok, error, truncated
    PublishDone, // request_id, ok, error, event (the published message on success)
    AuthChecked, // request_id, ok, error, status
    ActionDone,  // request_id, ok, error, status
    DownloadDone,// request_id, ok, error, path
};

struct NetEvent {
    NetEventKind kind{NetEventKind::Event};
    uint64_t request_id{0};
    std::string server;
    std::string topic;
    ConnectionState state{ConnectionState::Idle};
    int retry_in_seconds{0};
    bool ok{false};
    long status{0};
    std::string error;
    bool truncated{false};
    std::string path;
    core::Message event;
    std::vector<core::Message> events;
};

class NetEventQueue {
public:
    void push(NetEvent event) {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(std::move(event));
    }

    std::vector<NetEvent> drain() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<NetEvent> out(std::make_move_iterator(events_.begin()),
                                  std::make_move_iterator(events_.end()));
        events_.clear();
        return out;
    }

private:
    std::mutex mutex_;
    std::deque<NetEvent> events_;
};

}  // namespace net
