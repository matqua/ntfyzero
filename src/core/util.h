// SPDX-License-Identifier: MIT
// Small pure helpers shared by core, net and UI code.

#pragma once

#include "types.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace core {

std::string trim(std::string_view text);
std::string to_lower(std::string_view text);

// Normalises a server URL: trims, adds https:// when no scheme is given, lowercases the scheme
// and host, and removes trailing slashes. Returns an empty string for unusable input.
std::string normalize_server_url(std::string_view url);

// ntfy topic names: 1-64 characters of A-Z, a-z, 0-9, '_' and '-'.
bool is_valid_topic(std::string_view topic);

// "ntfy.sh" for "https://ntfy.sh", "host:8080/path" for "http://host:8080/path".
std::string server_display_name(std::string_view url);

std::string base64_encode(std::string_view data);
// Returns false on invalid input. Accepts padded and unpadded input.
bool base64_decode(std::string_view data, std::string& out);

// 64-bit FNV-1a as 16 lowercase hex digits. Stable across platforms; used for directory names.
std::string stable_hash_hex(std::string_view data);

bool is_valid_utf8(std::string_view text);

// First non-empty line, trimmed.
std::string first_line(std::string_view text);

// "7:30", "07:30" or "2215" as minutes after midnight; -1 when invalid.
int parse_clock_time(std::string_view text);

// Steps through ascending choices: starts at the largest choice not above current (else the
// first), moves by delta and stops at either end.
int step_choice(const std::vector<int>& choices, int current, int delta);

// Splits "a, b,,c" into {"a","b","c"} (trimmed, empties dropped).
std::vector<std::string> split_list(std::string_view text, char separator = ',');

// Formats a byte count as "512 B", "1.5 KB", "2.0 MB".
std::string format_size(int64_t bytes);

// The Authorization header value for a server, or empty when no auth is configured.
std::string authorization_header(const ServerConfig& server);

// Percent-encodes a string for use in a URL query value.
std::string url_encode(std::string_view text);

// Body text for display: decodes base64 bodies and replaces invalid UTF-8.
std::string display_body(const Message& message);

}  // namespace core
