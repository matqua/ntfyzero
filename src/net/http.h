// SPDX-License-Identifier: MIT
// Blocking libcurl requests. Call only from worker threads, never from the LVGL thread.

#pragma once

#include "types.h"

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace net {

// Calls curl_global_init once. Safe to call repeatedly.
void global_init();

std::string user_agent();

// The app version, e.g. "0.1.0".
std::string app_version();

struct HttpRequest {
    std::string method{"GET"};
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::string authorization;  // full header value, e.g. "Bearer tk_..."
    bool verify_tls{true};
    long connect_timeout_seconds{10};
    long timeout_seconds{30};        // total time; 0 for none (streaming)
    long low_speed_seconds{0};       // abort if under 1 byte/s for this long; 0 to disable
    int64_t max_body_bytes{4 * 1024 * 1024};  // abort when exceeded; 0 for no limit

    // Streaming: when set, body bytes go here instead of HttpResponse::body.
    std::function<void(const char*, size_t)> on_data;
    // Checked periodically; returning true aborts the transfer.
    std::function<bool()> should_abort;
};

struct HttpResponse {
    long status{0};                              // 0 when no HTTP response was received
    std::map<std::string, std::string> headers;  // lowercase names
    std::string body;
    std::string error;                           // transport error, empty on success
    bool aborted{false};                         // should_abort returned true
    bool too_large{false};                       // max_body_bytes exceeded

    bool ok() const { return error.empty() && status >= 200 && status < 300; }
    std::string header(const std::string& lowercase_name) const;
};

HttpResponse perform(const HttpRequest& request);

// Builds a request for a server with its auth and TLS settings applied.
HttpRequest make_request(const core::ServerConfig& server, std::string method, std::string url);

// A user-facing description of a failed response: ntfy's JSON error text when present.
std::string describe_failure(const HttpResponse& response);

// ntfy error code from a JSON error body ({"code":40101,...}), or 0.
int ntfy_error_code(const HttpResponse& response);

}  // namespace net
