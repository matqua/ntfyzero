// SPDX-License-Identifier: MIT

#include "types.h"

namespace core {

const char* event_type_name(EventType type) {
    switch (type) {
        case EventType::Open: return "open";
        case EventType::Keepalive: return "keepalive";
        case EventType::Message: return "message";
        case EventType::MessageDelete: return "message_delete";
        case EventType::MessageClear: return "message_clear";
        case EventType::PollRequest: return "poll_request";
        case EventType::Unknown: break;
    }
    return "unknown";
}

EventType event_type_from_name(const std::string& name) {
    if (name == "open") return EventType::Open;
    if (name == "keepalive") return EventType::Keepalive;
    if (name == "message") return EventType::Message;
    if (name == "message_delete") return EventType::MessageDelete;
    if (name == "message_clear") return EventType::MessageClear;
    if (name == "poll_request") return EventType::PollRequest;
    return EventType::Unknown;
}

bool is_persisted_event(EventType type) {
    return type == EventType::Message || type == EventType::MessageDelete ||
           type == EventType::MessageClear;
}

const char* action_type_name(ActionType type) {
    switch (type) {
        case ActionType::View: return "view";
        case ActionType::Http: return "http";
        case ActionType::Broadcast: return "broadcast";
        case ActionType::Copy: return "copy";
        case ActionType::Unknown: break;
    }
    return "unknown";
}

const char* auth_type_name(AuthType type) {
    switch (type) {
        case AuthType::Basic: return "basic";
        case AuthType::Token: return "token";
        case AuthType::None: break;
    }
    return "none";
}

AuthType auth_type_from_name(const std::string& name) {
    if (name == "basic") return AuthType::Basic;
    if (name == "token") return AuthType::Token;
    return AuthType::None;
}

PriorityBand priority_band(int priority) {
    if (priority >= 5) return PriorityBand::Urgent;
    if (priority == 4) return PriorityBand::High;
    return PriorityBand::Normal;
}

bool TopicAlertOverrides::has_overrides() const {
    return alerts_enabled || min_priority || sound || priority_tones || volume || popup ||
           flash || repeat_urgent || urgent_bypass;
}

}  // namespace core
