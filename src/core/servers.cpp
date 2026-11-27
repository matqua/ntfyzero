// SPDX-License-Identifier: MIT

#include "servers.h"

#include "util.h"

namespace core {

std::string validate_server(const ServerConfig& server) {
    if (normalize_server_url(server.url).empty()) {
        return "Enter a valid http or https URL";
    }
    switch (server.auth) {
        case AuthType::Basic:
            if (trim(server.username).empty()) {
                return "Enter a username, or set Login to None";
            }
            break;
        case AuthType::Token:
            if (trim(server.token).empty()) {
                return "Enter an access token, or set Login to None";
            }
            break;
        case AuthType::None:
            break;
    }
    return {};
}

std::string describe_auth(const ServerConfig& server) {
    switch (server.auth) {
        case AuthType::Basic:
            return "User " + server.username;
        case AuthType::Token:
            return "Access token";
        case AuthType::None:
            break;
    }
    return "No login";
}

std::string server_test_topics(const std::vector<std::string>& topics, size_t max_topics) {
    std::string joined;
    size_t count = 0;
    for (const auto& topic : topics) {
        if (count == max_topics) {
            break;
        }
        if (!is_valid_topic(topic)) {
            continue;
        }
        joined += (joined.empty() ? "" : ",") + topic;
        ++count;
    }
    return joined.empty() ? std::string(kServerProbeTopic) : joined;
}

ServerCheck describe_server_check(bool ok,
                                  long status,
                                  const std::string& error,
                                  bool probe_only,
                                  bool has_login) {
    if (ok) {
        if (!probe_only) {
            return {CheckLevel::Ok, "Connected: your topics are readable"};
        }
        return {CheckLevel::Ok, has_login ? "Connected: login accepted" : "Connected"};
    }
    if (status == 0) {
        return {CheckLevel::Error, "Cannot connect: " + (error.empty() ? "no response" : error)};
    }
    if (status == 401) {
        return {CheckLevel::Error, has_login ? "Login rejected: check the credentials"
                                             : "This server needs a login"};
    }
    if (status == 403) {
        if (!probe_only) {
            return {CheckLevel::Error, "No read access to your topics on this server"};
        }
        // A rejected login is 401; 403 means the login (if any) was accepted but the probe
        // topic is not readable, which is normal on private servers.
        return {CheckLevel::Warning, has_login ? "Login accepted; test topic not readable"
                                               : "Reachable; this server may need a login"};
    }
    if (status == 404) {
        return {CheckLevel::Error, "Not found: is this an ntfy server URL?"};
    }
    if (status >= 200 && status < 300) {
        return {CheckLevel::Error, "Unexpected response: is this an ntfy server?"};
    }
    if (status == 429) {
        return {CheckLevel::Warning, "Rate limited: try again later"};
    }
    return {CheckLevel::Error, "Server error " + std::to_string(status) +
                                   (error.empty() ? "" : ": " + error)};
}

}  // namespace core
