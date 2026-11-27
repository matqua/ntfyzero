// SPDX-License-Identifier: MIT

#include "http.h"

#include "util.h"

#include "nlohmann/json.hpp"

#include <curl/curl.h>

#include <mutex>

#ifndef NTFYZERO_VERSION
#define NTFYZERO_VERSION "dev"
#endif

namespace net {
namespace {

struct TransferState {
    const HttpRequest* request;
    HttpResponse* response;
    int64_t received{0};
};

size_t write_cb(char* data, size_t size, size_t count, void* user) {
    auto* state = static_cast<TransferState*>(user);
    const size_t bytes = size * count;
    state->received += static_cast<int64_t>(bytes);
    const auto limit = state->request->max_body_bytes;
    if (limit > 0 && state->received > limit) {
        state->response->too_large = true;
        return 0;  // aborts with CURLE_WRITE_ERROR
    }
    if (state->request->on_data) {
        state->request->on_data(data, bytes);
    } else {
        state->response->body.append(data, bytes);
    }
    return bytes;
}

size_t header_cb(char* data, size_t size, size_t count, void* user) {
    auto* state = static_cast<TransferState*>(user);
    const size_t bytes = size * count;
    std::string line(data, bytes);
    if (line.rfind("HTTP/", 0) == 0) {
        state->response->headers.clear();  // new response (e.g. after a redirect)
        return bytes;
    }
    const auto colon = line.find(':');
    if (colon != std::string::npos) {
        state->response->headers[core::to_lower(core::trim(line.substr(0, colon)))] =
            core::trim(line.substr(colon + 1));
    }
    return bytes;
}

int progress_cb(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    auto* state = static_cast<TransferState*>(user);
    if (state->request->should_abort && state->request->should_abort()) {
        state->response->aborted = true;
        return 1;
    }
    return 0;
}

}  // namespace

void global_init() {
    static std::once_flag once;
    std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

std::string user_agent() {
    return std::string("ntfyzero/") + NTFYZERO_VERSION;
}

std::string app_version() {
    return NTFYZERO_VERSION;
}

std::string HttpResponse::header(const std::string& lowercase_name) const {
    const auto it = headers.find(lowercase_name);
    return it == headers.end() ? std::string{} : it->second;
}

HttpResponse perform(const HttpRequest& request) {
    global_init();
    HttpResponse response;
    CURL* curl = curl_easy_init();
    if (!curl) {
        response.error = "curl_easy_init failed";
        return response;
    }

    TransferState state{&request, &response};
    char error_buffer[CURL_ERROR_SIZE] = {};
    const auto agent = user_agent();

    curl_easy_setopt(curl, CURLOPT_URL, request.url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, agent.c_str());
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error_buffer);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, request.connect_timeout_seconds);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, request.timeout_seconds);
    curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
    if (request.low_speed_seconds > 0) {
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, request.low_speed_seconds);
    }
    if (!request.verify_tls) {
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &state);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &state);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_cb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &state);

    if (request.method == "GET") {
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    } else if (request.method == "HEAD") {
        curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    } else {
        curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, request.method.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.body.data());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE,
                         static_cast<curl_off_t>(request.body.size()));
    }

    curl_slist* header_list = nullptr;
    for (const auto& [name, value] : request.headers) {
        header_list = curl_slist_append(header_list, (name + ": " + value).c_str());
    }
    if (!request.authorization.empty()) {
        header_list =
            curl_slist_append(header_list, ("Authorization: " + request.authorization).c_str());
    }
    if (request.method != "GET" && request.method != "HEAD") {
        // Without this curl sends "Expect: 100-continue" for larger bodies.
        header_list = curl_slist_append(header_list, "Expect:");
    }
    if (header_list) {
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header_list);
    }

    const CURLcode code = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response.status);
    if (code != CURLE_OK) {
        if (response.too_large) {
            response.error = "response too large";
        } else if (response.aborted) {
            response.error = "aborted";
        } else {
            response.error = error_buffer[0] ? error_buffer : curl_easy_strerror(code);
        }
    }

    curl_slist_free_all(header_list);
    curl_easy_cleanup(curl);
    return response;
}

HttpRequest make_request(const core::ServerConfig& server, std::string method, std::string url) {
    HttpRequest request;
    request.method = std::move(method);
    request.url = std::move(url);
    request.authorization = core::authorization_header(server);
    request.verify_tls = server.verify_tls;
    return request;
}

int ntfy_error_code(const HttpResponse& response) {
    const auto json = nlohmann::json::parse(response.body, nullptr, false);
    if (json.is_object()) {
        const auto it = json.find("code");
        if (it != json.end() && it->is_number_integer()) {
            return it->get<int>();
        }
    }
    return 0;
}

std::string describe_failure(const HttpResponse& response) {
    if (!response.error.empty()) {
        return response.error;
    }
    const auto json = nlohmann::json::parse(response.body, nullptr, false);
    if (json.is_object()) {
        const auto it = json.find("error");
        if (it != json.end() && it->is_string()) {
            return "HTTP " + std::to_string(response.status) + ": " + it->get<std::string>();
        }
    }
    switch (response.status) {
        case 401: return "HTTP 401: authentication failed";
        case 403: return "HTTP 403: access denied";
        case 404: return "HTTP 404: not found";
        case 429: return "HTTP 429: rate limited";
        default: break;
    }
    return "HTTP " + std::to_string(response.status);
}

}  // namespace net
