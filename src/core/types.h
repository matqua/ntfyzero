// SPDX-License-Identifier: MIT
// Protocol and application data types. Pure C++: no LVGL, no curl.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace core {

// Seconds since the Unix epoch.
using UnixTime = int64_t;

enum class EventType {
    Open,
    Keepalive,
    Message,
    MessageDelete,
    MessageClear,
    PollRequest,
    Unknown,
};

const char* event_type_name(EventType type);
EventType event_type_from_name(const std::string& name);

// True for the event types that change client state and are stored by the server.
bool is_persisted_event(EventType type);

enum class ActionType {
    View,
    Http,
    Broadcast,
    Copy,
    Unknown,
};

const char* action_type_name(ActionType type);

struct Action {
    std::string id;
    ActionType type{ActionType::Unknown};
    std::string label;
    bool clear{false};
    std::string url;     // view, http
    std::string method;  // http; empty means POST
    std::map<std::string, std::string> headers;
    std::string body;
    std::string value;   // copy

    std::string effective_method() const { return method.empty() ? "POST" : method; }
};

struct Attachment {
    std::string name;
    std::string url;
    std::string type;
    int64_t size{0};      // 0 when unknown
    UnixTime expires{0};  // 0 when unknown
};

// One ntfy event as received on the wire, plus local state for stored messages.
struct Message {
    std::string id;
    UnixTime time{0};
    UnixTime expires{0};
    EventType event{EventType::Unknown};
    std::string topic;
    std::string sequence_id;  // as received; may be empty
    std::string title;
    std::string body;         // the "message" field
    int priority{3};          // always 1..5 after parsing
    std::vector<std::string> tags;
    std::string click;
    std::string icon;
    std::vector<Action> actions;
    std::optional<Attachment> attachment;
    std::string content_type;
    std::string encoding;

    // Local state (persisted, never sent by the server).
    bool read{false};
    bool deleted{false};  // tombstone: deleted or superseded; kept for de-duplication

    // Missing sequence_id is equal to id.
    const std::string& effective_sequence_id() const {
        return sequence_id.empty() ? id : sequence_id;
    }
    bool is_markdown() const { return content_type == "text/markdown"; }
};

enum class AuthType {
    None,
    Basic,
    Token,
};

const char* auth_type_name(AuthType type);
AuthType auth_type_from_name(const std::string& name);

struct ServerConfig {
    std::string url;  // normalised base URL, e.g. "https://ntfy.sh"
    AuthType auth{AuthType::None};
    std::string username;
    std::string password;
    std::string token;
    bool verify_tls{true};
};

// Priority bands used for tone selection.
enum class PriorityBand {
    Normal,  // 1-3
    High,    // 4
    Urgent,  // 5
};

PriorityBand priority_band(int priority);

// Tone per priority band. An empty string means "use the default tone".
struct PriorityTones {
    std::string normal;
    std::string high;
    std::string urgent;

    bool operator==(const PriorityTones& other) const {
        return normal == other.normal && high == other.high && urgent == other.urgent;
    }
};

struct QuietHours {
    bool enabled{false};
    int start_minute{22 * 60};  // minutes after local midnight
    int end_minute{7 * 60};
};

// Global alert settings (section 4, "Global" column).
struct GlobalAlertSettings {
    bool alerts_enabled{true};
    int min_priority{1};
    bool sound_enabled{true};
    std::string tone{"chime"};
    bool tones_by_priority{true};
    PriorityTones priority_tones{"", "", "alarm"};
    int volume{80};  // 0..100, app-level gain
    bool popup{true};
    bool flash{true};          // flash screen for high and urgent
    bool repeat_urgent{false};  // repeat until acknowledged, urgent only
    int repeat_interval_seconds{30};
    QuietHours quiet_hours;
    bool urgent_bypass{true};  // priority 5 bypasses quiet hours and mute
};

// Muted forever ("until re-enabled").
constexpr UnixTime kMutedForever = INT64_MAX;

// Per-topic sound choice: off, or on with a tone.
struct SoundChoice {
    bool enabled{true};
    std::string tone;

    bool operator==(const SoundChoice& other) const {
        return enabled == other.enabled && tone == other.tone;
    }
};

// Per-topic overrides. An empty optional inherits the global value.
struct TopicAlertOverrides {
    std::optional<bool> alerts_enabled;
    std::optional<int> min_priority;
    UnixTime muted_until{0};  // 0: not muted; kMutedForever: until re-enabled
    std::optional<SoundChoice> sound;
    std::optional<PriorityTones> priority_tones;  // set: by-priority tones on, with these tones
    std::optional<int> volume;
    std::optional<bool> popup;
    std::optional<bool> flash;
    std::optional<bool> repeat_urgent;
    std::optional<bool> urgent_bypass;

    bool is_muted(UnixTime now) const { return muted_until != 0 && now < muted_until; }
    bool has_overrides() const;
};

struct Subscription {
    std::string server;        // normalised base URL
    std::string topic;
    std::string display_name;  // optional
    std::string last_id;       // last persisted event ID, used as since=
    UnixTime last_time{0};     // time of that event, or of the history fetch when there is none
    bool history_fetched{false};
    TopicAlertOverrides alerts;

    const std::string& label() const { return display_name.empty() ? topic : display_name; }
};

struct AppSettings {
    bool dark_mode{false};
    std::string default_server{"https://ntfy.sh"};
    int retention_days{30};
    int max_messages_per_topic{200};
    int attachment_max_kb{2048};
    // Text size steps from the default (0); each step is 1 px. See kMinTextSize/kMaxTextSize.
    int text_size{0};
};

constexpr int kMinTextSize = -2;
constexpr int kMaxTextSize = 3;

struct Settings {
    AppSettings app;
    GlobalAlertSettings alerts;
};

}  // namespace core
