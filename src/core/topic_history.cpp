// SPDX-License-Identifier: MIT

#include "topic_history.h"

#include <algorithm>

namespace core {
namespace {

constexpr size_t kMaxControlIds = 256;

}  // namespace

void TopicHistory::set_messages(std::vector<Message> messages) {
    messages_ = std::move(messages);
    std::stable_sort(messages_.begin(), messages_.end(), [](const Message& a, const Message& b) {
        return a.time < b.time;
    });
}

void TopicHistory::set_control_ids(std::deque<std::string> ids) {
    control_ids_ = std::move(ids);
    while (control_ids_.size() > kMaxControlIds) {
        control_ids_.pop_front();
    }
}

bool TopicHistory::has_id(const std::string& id) const {
    return std::any_of(messages_.begin(), messages_.end(), [&](const Message& m) {
        return m.id == id;
    });
}

void TopicHistory::remember_control_id(const std::string& id) {
    control_ids_.push_back(id);
    while (control_ids_.size() > kMaxControlIds) {
        control_ids_.pop_front();
    }
}

ApplyResult TopicHistory::apply(const Message& event) {
    ApplyResult result;
    switch (event.event) {
        case EventType::Message: {
            if (event.id.empty()) {
                return result;
            }
            if (has_id(event.id)) {
                result.kind = ApplyKind::Duplicate;
                return result;
            }
            const auto& sequence = event.effective_sequence_id();
            Message incoming = event;
            incoming.read = false;
            incoming.deleted = false;

            // A later live message with the same sequence already exists: keep this one as a
            // tombstone only (out-of-order replay).
            const bool newer_exists = std::any_of(
                messages_.begin(), messages_.end(), [&](const Message& m) {
                    return !m.deleted && m.effective_sequence_id() == sequence &&
                           m.time > incoming.time;
                });
            if (newer_exists) {
                incoming.deleted = true;
                messages_.push_back(std::move(incoming));
                set_messages(std::move(messages_));
                result.kind = ApplyKind::Superseded;
                return result;
            }

            size_t replaced = 0;
            for (auto& m : messages_) {
                if (!m.deleted && m.effective_sequence_id() == sequence) {
                    m.deleted = true;
                    ++replaced;
                }
            }
            messages_.push_back(std::move(incoming));
            set_messages(std::move(messages_));
            result.kind = replaced ? ApplyKind::Replaced : ApplyKind::Added;
            result.changed = replaced;
            return result;
        }
        case EventType::MessageClear:
        case EventType::MessageDelete: {
            if (event.id.empty()) {
                return result;
            }
            if (std::find(control_ids_.begin(), control_ids_.end(), event.id) != control_ids_.end()) {
                result.kind = ApplyKind::Duplicate;
                return result;
            }
            remember_control_id(event.id);
            const auto& sequence = event.effective_sequence_id();
            const bool is_delete = event.event == EventType::MessageDelete;
            for (auto& m : messages_) {
                // Only messages published before (or with) the control event are affected.
                if (m.deleted || m.effective_sequence_id() != sequence || m.time > event.time) {
                    continue;
                }
                if (is_delete) {
                    m.deleted = true;
                    ++result.changed;
                } else if (!m.read) {
                    m.read = true;
                    ++result.changed;
                }
            }
            result.kind = is_delete ? ApplyKind::Deleted : ApplyKind::Cleared;
            return result;
        }
        default:
            return result;
    }
}

std::vector<const Message*> TopicHistory::live_newest_first() const {
    std::vector<const Message*> out;
    for (auto it = messages_.rbegin(); it != messages_.rend(); ++it) {
        if (!it->deleted) {
            out.push_back(&*it);
        }
    }
    return out;
}

size_t TopicHistory::live_count() const {
    return static_cast<size_t>(std::count_if(messages_.begin(), messages_.end(), [](const Message& m) {
        return !m.deleted;
    }));
}

size_t TopicHistory::unread_count() const {
    return static_cast<size_t>(std::count_if(messages_.begin(), messages_.end(), [](const Message& m) {
        return !m.deleted && !m.read;
    }));
}

const Message* TopicHistory::find(const std::string& id) const {
    for (const auto& m : messages_) {
        if (m.id == id) {
            return &m;
        }
    }
    return nullptr;
}

const Message* TopicHistory::latest_live() const {
    for (auto it = messages_.rbegin(); it != messages_.rend(); ++it) {
        if (!it->deleted) {
            return &*it;
        }
    }
    return nullptr;
}

bool TopicHistory::mark_read(const std::string& id) {
    for (auto& m : messages_) {
        if (m.id == id && !m.deleted && !m.read) {
            m.read = true;
            return true;
        }
    }
    return false;
}

size_t TopicHistory::mark_all_read() {
    size_t changed = 0;
    for (auto& m : messages_) {
        if (!m.deleted && !m.read) {
            m.read = true;
            ++changed;
        }
    }
    return changed;
}

bool TopicHistory::remove(const std::string& id) {
    for (auto& m : messages_) {
        if (m.id == id && !m.deleted) {
            m.deleted = true;
            return true;
        }
    }
    return false;
}

size_t TopicHistory::clear() {
    size_t changed = 0;
    for (auto& m : messages_) {
        if (!m.deleted) {
            m.deleted = true;
            ++changed;
        }
    }
    return changed;
}

size_t TopicHistory::prune(UnixTime now, int64_t max_age_seconds, size_t max_live) {
    const size_t before = messages_.size();
    const UnixTime cutoff = now - max_age_seconds;
    messages_.erase(std::remove_if(messages_.begin(), messages_.end(),
                                   [&](const Message& m) { return m.time < cutoff; }),
                    messages_.end());

    // Keep the newest max_live live messages and the newest max_live tombstones.
    size_t live_seen = 0;
    size_t dead_seen = 0;
    std::vector<bool> keep(messages_.size(), true);
    for (size_t i = messages_.size(); i-- > 0;) {
        auto& seen = messages_[i].deleted ? dead_seen : live_seen;
        if (++seen > max_live) {
            keep[i] = false;
        }
    }
    std::vector<Message> kept;
    kept.reserve(messages_.size());
    for (size_t i = 0; i < messages_.size(); ++i) {
        if (keep[i]) {
            kept.push_back(std::move(messages_[i]));
        }
    }
    messages_ = std::move(kept);
    return before - messages_.size();
}

}  // namespace core
