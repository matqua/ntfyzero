// SPDX-License-Identifier: MIT
// Message history for one topic: applies ntfy events with sequence_id semantics.

#pragma once

#include "types.h"

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

namespace core {

enum class ApplyKind {
    Added,      // a new live message
    Replaced,   // a new message replaced an earlier one with the same sequence_id
    Superseded, // stored as a tombstone: a newer message with its sequence_id already exists
    Duplicate,  // already seen (by ID); nothing changed
    Cleared,    // message_clear marked messages read
    Deleted,    // message_delete removed messages
    Ignored,    // event type carries no state, or nothing matched
};

struct ApplyResult {
    ApplyKind kind{ApplyKind::Ignored};
    size_t changed{0};  // messages whose read/deleted state changed

    // True when this event produced a message that should be considered for an alert.
    bool is_new_message() const { return kind == ApplyKind::Added || kind == ApplyKind::Replaced; }
};

class TopicHistory {
public:
    // Messages are kept oldest first. Deleted and superseded messages stay as tombstones so a
    // replay of the whole topic does not bring them back.
    const std::vector<Message>& messages() const { return messages_; }
    void set_messages(std::vector<Message> messages);

    ApplyResult apply(const Message& event);

    // Live (not deleted) messages, newest first.
    std::vector<const Message*> live_newest_first() const;
    size_t live_count() const;
    size_t unread_count() const;
    const Message* find(const std::string& id) const;
    const Message* latest_live() const;

    bool mark_read(const std::string& id);
    size_t mark_all_read();
    bool remove(const std::string& id);  // local delete: becomes a tombstone
    size_t clear();                      // local clear: all messages become tombstones

    // Drops messages older than max_age_seconds, keeps at most max_live live messages and at
    // most max_live tombstones (newest kept). Returns the number of records dropped.
    size_t prune(UnixTime now, int64_t max_age_seconds, size_t max_live);

    // IDs of message_clear/message_delete events already applied (bounded). Persisted so a replay
    // does not re-apply an old delete to a newer message with the same sequence_id.
    const std::deque<std::string>& control_ids() const { return control_ids_; }
    void set_control_ids(std::deque<std::string> ids);

private:
    bool has_id(const std::string& id) const;
    void remember_control_id(const std::string& id);

    std::vector<Message> messages_;
    std::deque<std::string> control_ids_;
};

}  // namespace core
