// SPDX-License-Identifier: MIT
// Server settings checks shared by the server edit screen and tests. Pure C++.

#pragma once

#include "types.h"

#include <string>
#include <vector>

namespace core {

// Topic used to test a server that has no subscribed topics. /auth only checks read access; it
// creates nothing on the server.
constexpr const char* kServerProbeTopic = "ntfyzero-test";

// Why a server config cannot be saved, or empty when it can.
std::string validate_server(const ServerConfig& server);

// Short description of a server's login: "No login", "User alice", "Access token".
std::string describe_auth(const ServerConfig& server);

// The topics part of a server test URL: the given topics joined by commas (at most max_topics),
// or the probe topic when there are none.
std::string server_test_topics(const std::vector<std::string>& topics, size_t max_topics = 20);

enum class CheckLevel { Ok, Warning, Error };

struct ServerCheck {
    CheckLevel level{CheckLevel::Error};
    std::string text;
};

// Interprets the result of GET <server>/<topics>/auth for the server test.
//   ok, status, error: the request result (status 0 when no HTTP response arrived)
//   probe_only: only the probe topic was checked (the server has no subscribed topics)
//   has_login: the server config sends credentials
ServerCheck describe_server_check(bool ok,
                                  long status,
                                  const std::string& error,
                                  bool probe_only,
                                  bool has_login);

}  // namespace core
