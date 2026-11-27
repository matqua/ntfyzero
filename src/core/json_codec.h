// SPDX-License-Identifier: MIT
// Wire parsing (NDJSON events) and persistence encoding for core types.
// No function here throws: malformed input yields an error result or defaults.

#pragma once

#include "types.h"

#include <cstddef>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace core {

struct ParseResult {
    bool ok{false};
    std::string error;
    Message event;
};

// Parses one line of a /json stream. Unknown fields are ignored and wrongly typed fields fall
// back to defaults. Fails for invalid JSON, a non-object, or a persisted event without an ID.
ParseResult parse_event(std::string_view line);

// Splits a byte stream into lines. Handles chunks that end mid-line and CRLF endings. Lines longer
// than max_line_bytes are discarded (and counted) so a misbehaving server cannot exhaust memory.
class LineSplitter {
public:
    explicit LineSplitter(size_t max_line_bytes = 1024 * 1024) : max_line_bytes_(max_line_bytes) {}

    void feed(std::string_view chunk, const std::function<void(std::string_view)>& on_line);
    void reset();
    size_t dropped_lines() const { return dropped_lines_; }
    size_t pending_bytes() const { return buffer_.size(); }

private:
    std::string buffer_;
    size_t max_line_bytes_;
    bool discarding_{false};
    size_t dropped_lines_{0};
};

// Persistence. encode_* return pretty JSON text; decode_* return false on unusable input and
// leave defaults in place for missing fields.
std::string encode_messages(const std::vector<Message>& messages,
                            const std::deque<std::string>& control_ids);
bool decode_messages(std::string_view text,
                     std::vector<Message>& messages,
                     std::deque<std::string>& control_ids,
                     std::string& error);

std::string encode_settings(const Settings& settings);
bool decode_settings(std::string_view text, Settings& settings, std::string& error);

std::string encode_servers(const std::vector<ServerConfig>& servers);
bool decode_servers(std::string_view text, std::vector<ServerConfig>& servers, std::string& error);

std::string encode_subscriptions(const std::vector<Subscription>& subscriptions);
bool decode_subscriptions(std::string_view text,
                          std::vector<Subscription>& subscriptions,
                          std::string& error);

}  // namespace core
