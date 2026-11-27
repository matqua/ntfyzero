// SPDX-License-Identifier: MIT

#include "json_codec.h"

#include "nlohmann/json.hpp"

#include <algorithm>
#include <cctype>

namespace core {
namespace {

using json = nlohmann::json;

std::string get_string(const json& object, const char* key, std::string fallback = {}) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        return fallback;
    }
    return it->get<std::string>();
}

int64_t get_int(const json& object, const char* key, int64_t fallback = 0) {
    const auto it = object.find(key);
    if (it == object.end()) {
        return fallback;
    }
    if (it->is_number_integer()) {
        return it->get<int64_t>();
    }
    if (it->is_number_unsigned()) {
        const auto value = it->get<uint64_t>();
        return value > static_cast<uint64_t>(INT64_MAX) ? INT64_MAX : static_cast<int64_t>(value);
    }
    if (it->is_number_float()) {
        return static_cast<int64_t>(it->get<double>());
    }
    return fallback;
}

bool get_bool(const json& object, const char* key, bool fallback) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_boolean()) {
        return fallback;
    }
    return it->get<bool>();
}

int clamp_int(int64_t value, int low, int high) {
    return static_cast<int>(std::clamp<int64_t>(value, low, high));
}

std::optional<bool> get_optional_bool(const json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_boolean()) {
        return std::nullopt;
    }
    return it->get<bool>();
}

std::optional<int> get_optional_int(const json& object, const char* key, int low, int high) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) {
        return std::nullopt;
    }
    return clamp_int(get_int(object, key), low, high);
}

int parse_priority(const json& object) {
    const auto it = object.find("priority");
    if (it == object.end() || !it->is_number()) {
        return 3;
    }
    const auto value = get_int(object, "priority", 3);
    if (value < 1 || value > 5) {
        return 3;  // absent, 0 or out of range means default
    }
    return static_cast<int>(value);
}

ActionType parse_action_type(const std::string& name) {
    const auto lower = [&]() {
        std::string out = name;
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        return out;
    }();
    if (lower == "view") return ActionType::View;
    if (lower == "http") return ActionType::Http;
    if (lower == "broadcast") return ActionType::Broadcast;
    if (lower == "copy") return ActionType::Copy;
    return ActionType::Unknown;
}

Action parse_action(const json& object) {
    Action action;
    action.id = get_string(object, "id");
    action.type = parse_action_type(get_string(object, "action"));
    action.label = get_string(object, "label");
    action.clear = get_bool(object, "clear", false);
    action.url = get_string(object, "url");
    action.method = get_string(object, "method");
    action.body = get_string(object, "body");
    action.value = get_string(object, "value");
    const auto headers = object.find("headers");
    if (headers != object.end() && headers->is_object()) {
        for (const auto& [key, value] : headers->items()) {
            if (value.is_string()) {
                action.headers[key] = value.get<std::string>();
            }
        }
    }
    return action;
}

// Fills the wire fields shared by parsing and persistence.
void read_message_fields(const json& object, Message& message) {
    message.id = get_string(object, "id");
    message.time = get_int(object, "time");
    message.expires = get_int(object, "expires");
    message.event = event_type_from_name(get_string(object, "event"));
    message.topic = get_string(object, "topic");
    message.sequence_id = get_string(object, "sequence_id");
    message.title = get_string(object, "title");
    message.body = get_string(object, "message");
    message.priority = parse_priority(object);
    message.click = get_string(object, "click");
    message.icon = get_string(object, "icon");
    message.content_type = get_string(object, "content_type");
    message.encoding = get_string(object, "encoding");

    const auto tags = object.find("tags");
    if (tags != object.end() && tags->is_array()) {
        for (const auto& tag : *tags) {
            if (tag.is_string()) {
                message.tags.push_back(tag.get<std::string>());
            }
        }
    }

    const auto actions = object.find("actions");
    if (actions != object.end() && actions->is_array()) {
        for (const auto& item : *actions) {
            if (item.is_object() && message.actions.size() < 3) {
                message.actions.push_back(parse_action(item));
            }
        }
    }

    const auto attachment = object.find("attachment");
    if (attachment != object.end() && attachment->is_object()) {
        Attachment value;
        value.name = get_string(*attachment, "name");
        value.url = get_string(*attachment, "url");
        value.type = get_string(*attachment, "type");
        value.size = std::max<int64_t>(0, get_int(*attachment, "size"));
        value.expires = get_int(*attachment, "expires");
        if (!value.url.empty() || !value.name.empty()) {
            message.attachment = std::move(value);
        }
    }
}

json action_to_json(const Action& action) {
    json object = {
        {"id", action.id},
        {"action", action_type_name(action.type)},
        {"label", action.label},
        {"clear", action.clear},
    };
    if (!action.url.empty()) object["url"] = action.url;
    if (!action.method.empty()) object["method"] = action.method;
    if (!action.headers.empty()) object["headers"] = action.headers;
    if (!action.body.empty()) object["body"] = action.body;
    if (!action.value.empty()) object["value"] = action.value;
    return object;
}

json message_to_json(const Message& message) {
    json object = {
        {"id", message.id},
        {"time", message.time},
        {"event", event_type_name(message.event)},
        {"topic", message.topic},
        {"priority", message.priority},
        {"read", message.read},
        {"deleted", message.deleted},
    };
    if (message.expires) object["expires"] = message.expires;
    if (!message.sequence_id.empty()) object["sequence_id"] = message.sequence_id;
    if (!message.title.empty()) object["title"] = message.title;
    if (!message.body.empty()) object["message"] = message.body;
    if (!message.tags.empty()) object["tags"] = message.tags;
    if (!message.click.empty()) object["click"] = message.click;
    if (!message.icon.empty()) object["icon"] = message.icon;
    if (!message.content_type.empty()) object["content_type"] = message.content_type;
    if (!message.encoding.empty()) object["encoding"] = message.encoding;
    if (!message.actions.empty()) {
        json actions = json::array();
        for (const auto& action : message.actions) {
            actions.push_back(action_to_json(action));
        }
        object["actions"] = std::move(actions);
    }
    if (message.attachment) {
        const auto& a = *message.attachment;
        object["attachment"] = {
            {"name", a.name}, {"url", a.url}, {"type", a.type},
            {"size", a.size}, {"expires", a.expires},
        };
    }
    return object;
}

json tones_to_json(const PriorityTones& tones) {
    return {{"normal", tones.normal}, {"high", tones.high}, {"urgent", tones.urgent}};
}

PriorityTones tones_from_json(const json& object, PriorityTones fallback) {
    if (!object.is_object()) {
        return fallback;
    }
    fallback.normal = get_string(object, "normal", fallback.normal);
    fallback.high = get_string(object, "high", fallback.high);
    fallback.urgent = get_string(object, "urgent", fallback.urgent);
    return fallback;
}

json parse_document(std::string_view text, std::string& error) {
    json document = json::parse(text.begin(), text.end(), nullptr, false);
    if (document.is_discarded()) {
        error = "invalid JSON";
    }
    return document;
}

}  // namespace

ParseResult parse_event(std::string_view line) {
    ParseResult result;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) {
        line.remove_suffix(1);
    }
    if (line.empty()) {
        result.error = "empty line";
        return result;
    }

    std::string error;
    const json object = parse_document(line, error);
    if (!error.empty()) {
        result.error = error;
        return result;
    }
    if (!object.is_object()) {
        result.error = "not a JSON object";
        return result;
    }

    read_message_fields(object, result.event);
    if (result.event.event == EventType::Unknown && object.contains("event")) {
        // Keep unknown events parseable so callers can ignore them explicitly.
        result.ok = true;
        return result;
    }
    if (!object.contains("event")) {
        result.error = "missing event";
        return result;
    }
    if (is_persisted_event(result.event.event) && result.event.id.empty()) {
        result.error = "missing id";
        return result;
    }
    if (is_persisted_event(result.event.event) && result.event.topic.empty()) {
        result.error = "missing topic";
        return result;
    }
    result.ok = true;
    return result;
}

void LineSplitter::feed(std::string_view chunk,
                        const std::function<void(std::string_view)>& on_line) {
    while (!chunk.empty()) {
        const auto newline = chunk.find('\n');
        const auto part = chunk.substr(0, newline);
        if (!discarding_) {
            if (buffer_.size() + part.size() > max_line_bytes_) {
                discarding_ = true;
                buffer_.clear();
            } else {
                buffer_.append(part.data(), part.size());
            }
        }
        if (newline == std::string_view::npos) {
            return;
        }
        if (discarding_) {
            ++dropped_lines_;
            discarding_ = false;
        } else {
            std::string_view line(buffer_);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            if (!line.empty()) {
                on_line(line);
            }
        }
        buffer_.clear();
        chunk.remove_prefix(newline + 1);
    }
}

void LineSplitter::reset() {
    buffer_.clear();
    discarding_ = false;
}

std::string encode_messages(const std::vector<Message>& messages,
                            const std::deque<std::string>& control_ids) {
    json array = json::array();
    for (const auto& message : messages) {
        array.push_back(message_to_json(message));
    }
    json ids = json::array();
    for (const auto& id : control_ids) {
        ids.push_back(id);
    }
    json document = {
        {"version", 1}, {"messages", std::move(array)}, {"control_ids", std::move(ids)}};
    return document.dump(1, ' ', false, json::error_handler_t::replace) + "\n";
}

bool decode_messages(std::string_view text,
                     std::vector<Message>& messages,
                     std::deque<std::string>& control_ids,
                     std::string& error) {
    messages.clear();
    control_ids.clear();
    const json document = parse_document(text, error);
    if (!error.empty()) {
        return false;
    }
    const auto it = document.is_object() ? document.find("messages") : document.end();
    if (!document.is_object() || it == document.end() || !it->is_array()) {
        error = "missing messages array";
        return false;
    }
    for (const auto& item : *it) {
        if (!item.is_object()) {
            continue;
        }
        Message message;
        read_message_fields(item, message);
        message.read = get_bool(item, "read", false);
        message.deleted = get_bool(item, "deleted", false);
        if (message.id.empty()) {
            continue;
        }
        if (message.event == EventType::Unknown) {
            message.event = EventType::Message;
        }
        messages.push_back(std::move(message));
    }
    if (const auto ids = document.find("control_ids"); ids != document.end() && ids->is_array()) {
        for (const auto& id : *ids) {
            if (id.is_string()) {
                control_ids.push_back(id.get<std::string>());
            }
        }
    }
    return true;
}

std::string encode_settings(const Settings& settings) {
    const auto& app = settings.app;
    const auto& alerts = settings.alerts;
    json document = {
        {"version", 1},
        {"app",
         {
             {"dark_mode", app.dark_mode},
             {"default_server", app.default_server},
             {"retention_days", app.retention_days},
             {"max_messages_per_topic", app.max_messages_per_topic},
             {"attachment_max_kb", app.attachment_max_kb},
             {"text_size", app.text_size},
         }},
        {"alerts",
         {
             {"enabled", alerts.alerts_enabled},
             {"min_priority", alerts.min_priority},
             {"sound", alerts.sound_enabled},
             {"tone", alerts.tone},
             {"tones_by_priority", alerts.tones_by_priority},
             {"priority_tones", tones_to_json(alerts.priority_tones)},
             {"volume", alerts.volume},
             {"popup", alerts.popup},
             {"flash", alerts.flash},
             {"repeat_urgent", alerts.repeat_urgent},
             {"repeat_interval_seconds", alerts.repeat_interval_seconds},
             {"quiet_hours",
              {
                  {"enabled", alerts.quiet_hours.enabled},
                  {"start_minute", alerts.quiet_hours.start_minute},
                  {"end_minute", alerts.quiet_hours.end_minute},
              }},
             {"urgent_bypass", alerts.urgent_bypass},
         }},
    };
    return document.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool decode_settings(std::string_view text, Settings& settings, std::string& error) {
    const json document = parse_document(text, error);
    if (!error.empty()) {
        return false;
    }
    if (!document.is_object()) {
        error = "settings must be an object";
        return false;
    }
    const Settings defaults;
    if (const auto it = document.find("app"); it != document.end() && it->is_object()) {
        auto& app = settings.app;
        app.dark_mode = get_bool(*it, "dark_mode", app.dark_mode);
        app.default_server = get_string(*it, "default_server", app.default_server);
        app.retention_days = clamp_int(get_int(*it, "retention_days", app.retention_days), 1, 365);
        app.max_messages_per_topic =
            clamp_int(get_int(*it, "max_messages_per_topic", app.max_messages_per_topic), 10, 2000);
        app.attachment_max_kb =
            clamp_int(get_int(*it, "attachment_max_kb", app.attachment_max_kb), 0, 20480);
        app.text_size =
            clamp_int(get_int(*it, "text_size", app.text_size), kMinTextSize, kMaxTextSize);
    }
    if (const auto it = document.find("alerts"); it != document.end() && it->is_object()) {
        auto& a = settings.alerts;
        a.alerts_enabled = get_bool(*it, "enabled", a.alerts_enabled);
        a.min_priority = clamp_int(get_int(*it, "min_priority", a.min_priority), 1, 5);
        a.sound_enabled = get_bool(*it, "sound", a.sound_enabled);
        a.tone = get_string(*it, "tone", a.tone);
        a.tones_by_priority = get_bool(*it, "tones_by_priority", a.tones_by_priority);
        if (const auto tones = it->find("priority_tones"); tones != it->end()) {
            a.priority_tones = tones_from_json(*tones, a.priority_tones);
        }
        a.volume = clamp_int(get_int(*it, "volume", a.volume), 0, 100);
        a.popup = get_bool(*it, "popup", a.popup);
        a.flash = get_bool(*it, "flash", a.flash);
        a.repeat_urgent = get_bool(*it, "repeat_urgent", a.repeat_urgent);
        a.repeat_interval_seconds =
            clamp_int(get_int(*it, "repeat_interval_seconds", a.repeat_interval_seconds), 5, 600);
        if (const auto quiet = it->find("quiet_hours"); quiet != it->end() && quiet->is_object()) {
            a.quiet_hours.enabled = get_bool(*quiet, "enabled", a.quiet_hours.enabled);
            a.quiet_hours.start_minute =
                clamp_int(get_int(*quiet, "start_minute", a.quiet_hours.start_minute), 0, 1439);
            a.quiet_hours.end_minute =
                clamp_int(get_int(*quiet, "end_minute", a.quiet_hours.end_minute), 0, 1439);
        }
        a.urgent_bypass = get_bool(*it, "urgent_bypass", a.urgent_bypass);
    }
    return true;
}

std::string encode_servers(const std::vector<ServerConfig>& servers) {
    json array = json::array();
    for (const auto& server : servers) {
        array.push_back({
            {"url", server.url},
            {"auth", auth_type_name(server.auth)},
            {"username", server.username},
            {"password", server.password},
            {"token", server.token},
            {"verify_tls", server.verify_tls},
        });
    }
    json document = {{"version", 1}, {"servers", std::move(array)}};
    return document.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool decode_servers(std::string_view text, std::vector<ServerConfig>& servers, std::string& error) {
    servers.clear();
    const json document = parse_document(text, error);
    if (!error.empty()) {
        return false;
    }
    const auto it = document.is_object() ? document.find("servers") : document.end();
    if (!document.is_object() || it == document.end() || !it->is_array()) {
        error = "missing servers array";
        return false;
    }
    for (const auto& item : *it) {
        if (!item.is_object()) {
            continue;
        }
        ServerConfig server;
        server.url = get_string(item, "url");
        server.auth = auth_type_from_name(get_string(item, "auth"));
        server.username = get_string(item, "username");
        server.password = get_string(item, "password");
        server.token = get_string(item, "token");
        server.verify_tls = get_bool(item, "verify_tls", true);
        if (!server.url.empty()) {
            servers.push_back(std::move(server));
        }
    }
    return true;
}

std::string encode_subscriptions(const std::vector<Subscription>& subscriptions) {
    json array = json::array();
    for (const auto& sub : subscriptions) {
        const auto& o = sub.alerts;
        json alerts = json::object();
        if (o.alerts_enabled) alerts["enabled"] = *o.alerts_enabled;
        if (o.min_priority) alerts["min_priority"] = *o.min_priority;
        if (o.muted_until) alerts["muted_until"] = o.muted_until;
        if (o.sound) alerts["sound"] = {{"enabled", o.sound->enabled}, {"tone", o.sound->tone}};
        if (o.priority_tones) alerts["priority_tones"] = tones_to_json(*o.priority_tones);
        if (o.volume) alerts["volume"] = *o.volume;
        if (o.popup) alerts["popup"] = *o.popup;
        if (o.flash) alerts["flash"] = *o.flash;
        if (o.repeat_urgent) alerts["repeat_urgent"] = *o.repeat_urgent;
        if (o.urgent_bypass) alerts["urgent_bypass"] = *o.urgent_bypass;
        array.push_back({
            {"server", sub.server},
            {"topic", sub.topic},
            {"display_name", sub.display_name},
            {"last_id", sub.last_id},
            {"last_time", sub.last_time},
            {"history_fetched", sub.history_fetched},
            {"alerts", std::move(alerts)},
        });
    }
    json document = {{"version", 1}, {"subscriptions", std::move(array)}};
    return document.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool decode_subscriptions(std::string_view text,
                          std::vector<Subscription>& subscriptions,
                          std::string& error) {
    subscriptions.clear();
    const json document = parse_document(text, error);
    if (!error.empty()) {
        return false;
    }
    const auto it = document.is_object() ? document.find("subscriptions") : document.end();
    if (!document.is_object() || it == document.end() || !it->is_array()) {
        error = "missing subscriptions array";
        return false;
    }
    for (const auto& item : *it) {
        if (!item.is_object()) {
            continue;
        }
        Subscription sub;
        sub.server = get_string(item, "server");
        sub.topic = get_string(item, "topic");
        sub.display_name = get_string(item, "display_name");
        sub.last_id = get_string(item, "last_id");
        sub.last_time = get_int(item, "last_time");
        sub.history_fetched = get_bool(item, "history_fetched", false);
        if (const auto a = item.find("alerts"); a != item.end() && a->is_object()) {
            auto& o = sub.alerts;
            o.alerts_enabled = get_optional_bool(*a, "enabled");
            o.min_priority = get_optional_int(*a, "min_priority", 1, 5);
            o.muted_until = std::max<int64_t>(0, get_int(*a, "muted_until"));
            if (const auto s = a->find("sound"); s != a->end() && s->is_object()) {
                o.sound = SoundChoice{get_bool(*s, "enabled", true), get_string(*s, "tone")};
            }
            if (const auto t = a->find("priority_tones"); t != a->end() && t->is_object()) {
                o.priority_tones = tones_from_json(*t, PriorityTones{});
            }
            o.volume = get_optional_int(*a, "volume", 0, 100);
            o.popup = get_optional_bool(*a, "popup");
            o.flash = get_optional_bool(*a, "flash");
            o.repeat_urgent = get_optional_bool(*a, "repeat_urgent");
            o.urgent_bypass = get_optional_bool(*a, "urgent_bypass");
        }
        if (!sub.server.empty() && !sub.topic.empty()) {
            subscriptions.push_back(std::move(sub));
        }
    }
    return true;
}

}  // namespace core
