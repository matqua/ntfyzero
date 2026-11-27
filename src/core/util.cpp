// SPDX-License-Identifier: MIT

#include "util.h"

#include <array>
#include <cctype>
#include <cstdio>
#include <string>

namespace core {

std::string trim(std::string_view text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string to_lower(std::string_view text) {
    std::string out(text);
    for (auto& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string normalize_server_url(std::string_view input) {
    std::string url = trim(input);
    if (url.empty()) {
        return {};
    }
    for (char c : url) {
        if (std::isspace(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) < 0x20) {
            return {};
        }
    }

    std::string scheme = "https";
    const auto scheme_end = url.find("://");
    if (scheme_end != std::string::npos) {
        scheme = to_lower(url.substr(0, scheme_end));
        url = url.substr(scheme_end + 3);
    }
    if (scheme != "http" && scheme != "https") {
        return {};
    }

    const auto path_start = url.find('/');
    std::string host = to_lower(url.substr(0, path_start));
    std::string path = path_start == std::string::npos ? std::string{} : url.substr(path_start);
    if (host.empty() || host.find_first_of("?#@") != std::string::npos) {
        return {};
    }
    if (path.find_first_of("?#") != std::string::npos) {
        return {};
    }
    while (!path.empty() && path.back() == '/') {
        path.pop_back();
    }
    return scheme + "://" + host + path;
}

bool is_valid_topic(std::string_view topic) {
    if (topic.empty() || topic.size() > 64) {
        return false;
    }
    for (char c : topic) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) {
            return false;
        }
    }
    return true;
}

std::string server_display_name(std::string_view url) {
    const auto pos = url.find("://");
    if (pos == std::string_view::npos) {
        return std::string(url);
    }
    return std::string(url.substr(pos + 3));
}

namespace {

constexpr char kBase64Alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int base64_value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+' || c == '-') return 62;
    if (c == '/' || c == '_') return 63;
    return -1;
}

}  // namespace

std::string base64_encode(std::string_view data) {
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i + 2 < data.size()) {
        const uint32_t n = (static_cast<uint8_t>(data[i]) << 16U) |
                           (static_cast<uint8_t>(data[i + 1]) << 8U) |
                           static_cast<uint8_t>(data[i + 2]);
        out += kBase64Alphabet[(n >> 18U) & 63U];
        out += kBase64Alphabet[(n >> 12U) & 63U];
        out += kBase64Alphabet[(n >> 6U) & 63U];
        out += kBase64Alphabet[n & 63U];
        i += 3;
    }
    const size_t rest = data.size() - i;
    if (rest == 1) {
        const uint32_t n = static_cast<uint8_t>(data[i]) << 16U;
        out += kBase64Alphabet[(n >> 18U) & 63U];
        out += kBase64Alphabet[(n >> 12U) & 63U];
        out += "==";
    } else if (rest == 2) {
        const uint32_t n = (static_cast<uint8_t>(data[i]) << 16U) |
                           (static_cast<uint8_t>(data[i + 1]) << 8U);
        out += kBase64Alphabet[(n >> 18U) & 63U];
        out += kBase64Alphabet[(n >> 12U) & 63U];
        out += kBase64Alphabet[(n >> 6U) & 63U];
        out += '=';
    }
    return out;
}

bool base64_decode(std::string_view data, std::string& out) {
    out.clear();
    uint32_t buffer = 0;
    int bits = 0;
    size_t padding = 0;
    for (char c : data) {
        if (c == '=') {
            ++padding;
            continue;
        }
        if (c == '\n' || c == '\r') {
            continue;
        }
        if (padding > 0) {
            return false;  // data after padding
        }
        const int value = base64_value(c);
        if (value < 0) {
            return false;
        }
        buffer = (buffer << 6U) | static_cast<uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((buffer >> static_cast<uint32_t>(bits)) & 0xFFU);
        }
    }
    return padding <= 2 && bits < 6;
}

std::string stable_hash_hex(std::string_view data) {
    uint64_t hash = 14695981039346656037ULL;
    for (char c : data) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 1099511628211ULL;
    }
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(hash));
    return text;
}

bool is_valid_utf8(std::string_view text) {
    size_t i = 0;
    while (i < text.size()) {
        const auto c = static_cast<uint8_t>(text[i]);
        size_t extra = 0;
        uint32_t code = 0;
        if (c < 0x80) {
            ++i;
            continue;
        }
        if ((c & 0xE0U) == 0xC0U) {
            extra = 1;
            code = c & 0x1FU;
        } else if ((c & 0xF0U) == 0xE0U) {
            extra = 2;
            code = c & 0x0FU;
        } else if ((c & 0xF8U) == 0xF0U) {
            extra = 3;
            code = c & 0x07U;
        } else {
            return false;
        }
        if (i + extra >= text.size()) {
            return false;
        }
        for (size_t k = 1; k <= extra; ++k) {
            const auto cc = static_cast<uint8_t>(text[i + k]);
            if ((cc & 0xC0U) != 0x80U) {
                return false;
            }
            code = (code << 6U) | (cc & 0x3FU);
        }
        const bool overlong = (extra == 1 && code < 0x80) || (extra == 2 && code < 0x800) ||
                              (extra == 3 && code < 0x10000);
        if (overlong || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
            return false;
        }
        i += extra + 1;
    }
    return true;
}

std::string first_line(std::string_view text) {
    size_t start = 0;
    while (start <= text.size()) {
        auto end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        auto line = trim(text.substr(start, end - start));
        if (!line.empty()) {
            return line;
        }
        if (end == text.size()) {
            break;
        }
        start = end + 1;
    }
    return {};
}

std::vector<std::string> split_list(std::string_view text, char separator) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        auto end = text.find(separator, start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        auto item = trim(text.substr(start, end - start));
        if (!item.empty()) {
            out.push_back(std::move(item));
        }
        start = end + 1;
    }
    return out;
}

std::string format_size(int64_t bytes) {
    char text[32];
    if (bytes < 1024) {
        std::snprintf(text, sizeof(text), "%lld B", static_cast<long long>(bytes));
    } else if (bytes < 1024 * 1024) {
        std::snprintf(text, sizeof(text), "%.1f KB", static_cast<double>(bytes) / 1024.0);
    } else {
        std::snprintf(text, sizeof(text), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    }
    return text;
}

std::string authorization_header(const ServerConfig& server) {
    switch (server.auth) {
        case AuthType::Basic:
            if (server.username.empty() && server.password.empty()) {
                return {};
            }
            return "Basic " + base64_encode(server.username + ":" + server.password);
        case AuthType::Token:
            if (server.token.empty()) {
                return {};
            }
            return "Bearer " + server.token;
        case AuthType::None:
            break;
    }
    return {};
}

std::string url_encode(std::string_view text) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (char c : text) {
        const auto u = static_cast<uint8_t>(c);
        if (std::isalnum(u) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += c;
        } else {
            out += '%';
            out += kHex[u >> 4U];
            out += kHex[u & 15U];
        }
    }
    return out;
}

std::string display_body(const Message& message) {
    std::string body = message.body;
    if (message.encoding == "base64") {
        std::string decoded;
        if (base64_decode(body, decoded)) {
            body = std::move(decoded);
        }
    }
    if (!is_valid_utf8(body)) {
        return "[binary message, " + format_size(static_cast<int64_t>(body.size())) + "]";
    }
    return body;
}

int step_choice(const std::vector<int>& choices, int current, int delta) {
    if (choices.empty()) {
        return current;
    }
    int index = 0;
    for (size_t i = 0; i < choices.size(); ++i) {
        if (choices[i] <= current) {
            index = static_cast<int>(i);
        }
    }
    const int last = static_cast<int>(choices.size()) - 1;
    index = index + delta < 0 ? 0 : (index + delta > last ? last : index + delta);
    return choices[static_cast<size_t>(index)];
}

int parse_clock_time(std::string_view text) {
    std::string digits;
    bool colon = false;
    size_t colon_at = 0;
    for (const char c : text) {
        if (c >= '0' && c <= '9') {
            digits += c;
        } else if (c == ':' && !colon) {
            colon = true;
            colon_at = digits.size();
        } else if (c != ' ') {
            return -1;
        }
    }
    int hours = 0;
    int minutes = 0;
    if (colon) {
        if (colon_at == 0 || colon_at > 2 || digits.size() - colon_at != 2) {
            return -1;
        }
        hours = std::stoi(digits.substr(0, colon_at));
        minutes = std::stoi(digits.substr(colon_at));
    } else if (digits.size() == 3 || digits.size() == 4) {
        hours = std::stoi(digits.substr(0, digits.size() - 2));
        minutes = std::stoi(digits.substr(digits.size() - 2));
    } else if (digits.size() == 1 || digits.size() == 2) {
        hours = std::stoi(digits);
    } else {
        return -1;
    }
    if (hours > 23 || minutes > 59) {
        return -1;
    }
    return hours * 60 + minutes;
}

}  // namespace core
