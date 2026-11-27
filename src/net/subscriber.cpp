// SPDX-License-Identifier: MIT

#include "subscriber.h"

#include "http.h"
#include "json_codec.h"
#include "util.h"

#include <algorithm>
#include <chrono>

namespace net {

const int kRetryDelaysSeconds[8] = {5, 10, 15, 20, 30, 45, 60, 120};

namespace {

// Server keepalives arrive every 45 s; treat 77 s of silence as a dead connection.
constexpr long kReadTimeoutSeconds = 77;
// Rate limiting (HTTP 429) waits at least this long.
constexpr int kRateLimitDelaySeconds = 120;

}  // namespace

const char* connection_state_name(ConnectionState state) {
    switch (state) {
        case ConnectionState::Idle: return "idle";
        case ConnectionState::Connecting: return "connecting";
        case ConnectionState::Connected: return "connected";
        case ConnectionState::Retrying: return "retrying";
        case ConnectionState::AuthFailed: return "auth-failed";
    }
    return "unknown";
}

int retry_delay_seconds(int attempt) {
    const int last = static_cast<int>(sizeof(kRetryDelaysSeconds) / sizeof(kRetryDelaysSeconds[0])) - 1;
    return kRetryDelaysSeconds[std::clamp(attempt, 0, last)];
}

std::string subscribe_url(const std::string& base,
                          const std::vector<std::string>& topics,
                          const std::string& since,
                          bool poll) {
    std::string url = base + "/";
    for (size_t i = 0; i < topics.size(); ++i) {
        if (i) {
            url += ',';
        }
        url += topics[i];
    }
    url += "/json";
    char separator = '?';
    if (!since.empty()) {
        url += separator;
        url += "since=" + core::url_encode(since);
        separator = '&';
    }
    if (poll) {
        url += separator;
        url += "poll=1";
    }
    return url;
}

ServerSubscriber::ServerSubscriber(core::ServerConfig server,
                                   std::vector<std::string> topics,
                                   std::string since,
                                   NetEventQueue& queue)
    : server_(std::move(server)), topics_(std::move(topics)), queue_(queue), since_(std::move(since)) {}

ServerSubscriber::~ServerSubscriber() {
    stop();
}

void ServerSubscriber::start() {
    if (thread_.joinable()) {
        return;
    }
    stop_ = false;
    thread_ = std::thread([this] { run(); });
}

void ServerSubscriber::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void ServerSubscriber::force_reconnect() {
    drop_ = true;
}

void ServerSubscriber::reconnect_now() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        retry_now_ = true;
    }
    drop_ = true;
    wake_.notify_all();
}

void ServerSubscriber::post_state(ConnectionState state, const std::string& error, int retry_in) {
    NetEvent event;
    event.kind = NetEventKind::Connection;
    event.server = server_.url;
    event.state = state;
    event.error = error;
    event.retry_in_seconds = retry_in;
    queue_.push(std::move(event));
}

bool ServerSubscriber::wait_or_stop(int seconds) {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait_for(lock, std::chrono::seconds(seconds),
                   [this] { return stop_.load() || retry_now_.load(); });
    retry_now_ = false;
    return stop_;
}

std::string ServerSubscriber::current_since() {
    std::lock_guard<std::mutex> lock(mutex_);
    return since_;
}

void ServerSubscriber::run() {
    int attempt = 0;
    while (!stop_) {
        drop_ = false;  // a drop requested between connections has nothing to drop
        post_state(ConnectionState::Connecting);
        bool opened = false;
        core::LineSplitter splitter;

        auto request = make_request(server_, "GET",
                                    subscribe_url(server_.url, topics_, current_since(), false));
        request.timeout_seconds = 0;
        request.low_speed_seconds = kReadTimeoutSeconds;
        request.max_body_bytes = 0;
        request.should_abort = [this] { return stop_.load() || drop_.load(); };
        request.on_data = [&](const char* data, size_t size) {
            splitter.feed(std::string_view(data, size), [&](std::string_view line) {
                auto parsed = core::parse_event(line);
                if (!parsed.ok) {
                    return;
                }
                if (parsed.event.event == core::EventType::Open && !opened) {
                    opened = true;
                    attempt = 0;
                    post_state(ConnectionState::Connected);
                    return;
                }
                if (!core::is_persisted_event(parsed.event.event)) {
                    return;
                }
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    since_ = parsed.event.id;
                }
                NetEvent event;
                event.kind = NetEventKind::Event;
                event.server = server_.url;
                event.topic = parsed.event.topic;
                event.event = std::move(parsed.event);
                queue_.push(std::move(event));
            });
        };

        const auto response = perform(request);
        drop_ = false;
        if (stop_) {
            break;
        }

        if (response.status == 401 || response.status == 403) {
            // Bad or missing credentials: stop until the settings change or reconnect_now().
            post_state(ConnectionState::AuthFailed, describe_failure(response));
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stop_.load() || retry_now_.load(); });
            retry_now_ = false;
            attempt = 0;
            continue;
        }

        int delay = retry_delay_seconds(attempt);
        if (response.status == 429) {
            delay = std::max(delay, kRateLimitDelaySeconds);
        }
        ++attempt;
        std::string error = response.ok() || response.status == 0
                                ? (response.error.empty() ? "connection closed" : response.error)
                                : describe_failure(response);
        post_state(ConnectionState::Retrying, error, delay);
        if (wait_or_stop(delay)) {
            break;
        }
    }
    post_state(ConnectionState::Idle);
}

}  // namespace net
