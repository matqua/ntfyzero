// SPDX-License-Identifier: MIT
// sequence_id replace, clear and delete semantics, de-duplication and pruning.

#include "test_harness.h"

#include "json_codec.h"
#include "topic_history.h"

#include <string>
#include <vector>

using namespace core;

namespace {

Message msg(const std::string& id, UnixTime time, const std::string& seq = "",
            const std::string& body = "body") {
    Message m;
    m.id = id;
    m.time = time;
    m.event = EventType::Message;
    m.topic = "t";
    m.sequence_id = seq;
    m.body = body;
    return m;
}

Message control(EventType type, const std::string& id, UnixTime time, const std::string& seq) {
    Message m;
    m.id = id;
    m.time = time;
    m.event = type;
    m.topic = "t";
    m.sequence_id = seq;
    return m;
}

// The sequence from reference/ntfy/internal/protocol-and-data-model.md.
std::vector<Message> doc_sequence() {
    return {
        msg("X1", 100),
        msg("X2", 101, "job-7", "first"),
        msg("X3", 102, "job-7", "update"),
        control(EventType::MessageClear, "C1", 103, "job-7"),
        control(EventType::MessageDelete, "D1", 104, "job-7"),
    };
}

}  // namespace

TEST(history_add_and_duplicate) {
    TopicHistory h;
    CHECK(h.apply(msg("a", 1)).kind == ApplyKind::Added);
    CHECK(h.apply(msg("a", 1)).kind == ApplyKind::Duplicate);
    CHECK_EQ(h.live_count(), 1u);
    CHECK_EQ(h.unread_count(), 1u);
}

TEST(history_ignores_stateless_events) {
    TopicHistory h;
    CHECK(h.apply(control(EventType::Open, "o", 1, "")).kind == ApplyKind::Ignored);
    CHECK(h.apply(control(EventType::Keepalive, "k", 1, "")).kind == ApplyKind::Ignored);
    CHECK(h.apply(control(EventType::PollRequest, "p", 1, "")).kind == ApplyKind::Ignored);
    CHECK(h.messages().empty());
}

TEST(history_sequence_replace) {
    TopicHistory h;
    h.apply(msg("X2", 101, "job-7", "first"));
    const auto r = h.apply(msg("X3", 102, "job-7", "update"));
    CHECK(r.kind == ApplyKind::Replaced);
    CHECK(r.is_new_message());
    CHECK_EQ(h.live_count(), 1u);
    CHECK_EQ(h.latest_live()->body, "update");
    CHECK(h.find("X2")->deleted);  // tombstone kept
}

TEST(history_sequence_id_defaults_to_id) {
    TopicHistory h;
    h.apply(msg("abc", 100));
    // An update published with the first message's ID as its sequence ID replaces it.
    CHECK(h.apply(msg("def", 101, "abc", "v2")).kind == ApplyKind::Replaced);
    CHECK_EQ(h.live_count(), 1u);
}

TEST(history_clear_marks_read) {
    TopicHistory h;
    h.apply(msg("X2", 101, "job-7"));
    h.apply(msg("other", 101));
    const auto r = h.apply(control(EventType::MessageClear, "C1", 103, "job-7"));
    CHECK(r.kind == ApplyKind::Cleared);
    CHECK_EQ(r.changed, 1u);
    CHECK(h.find("X2")->read);
    CHECK(!h.find("other")->read);
    CHECK_EQ(h.unread_count(), 1u);
}

TEST(history_delete_removes) {
    TopicHistory h;
    h.apply(msg("X2", 101, "job-7"));
    const auto r = h.apply(control(EventType::MessageDelete, "D1", 104, "job-7"));
    CHECK(r.kind == ApplyKind::Deleted);
    CHECK_EQ(h.live_count(), 0u);
}

TEST(history_doc_sequence) {
    TopicHistory h;
    std::vector<ApplyKind> kinds;
    for (const auto& e : doc_sequence()) {
        kinds.push_back(h.apply(e).kind);
    }
    CHECK(kinds[0] == ApplyKind::Added);
    CHECK(kinds[1] == ApplyKind::Added);
    CHECK(kinds[2] == ApplyKind::Replaced);
    CHECK(kinds[3] == ApplyKind::Cleared);
    CHECK(kinds[4] == ApplyKind::Deleted);
    CHECK_EQ(h.live_count(), 1u);
    CHECK_EQ(h.latest_live()->id, "X1");
}

TEST(history_full_replay_is_deduplicated) {
    TopicHistory h;
    for (const auto& e : doc_sequence()) {
        h.apply(e);
    }
    const auto before = h.messages().size();
    // An unknown since= marker makes the server replay the whole topic.
    size_t new_messages = 0;
    for (const auto& e : doc_sequence()) {
        if (h.apply(e).is_new_message()) {
            ++new_messages;
        }
    }
    CHECK_EQ(new_messages, 0u);
    CHECK_EQ(h.messages().size(), before);
    CHECK_EQ(h.live_count(), 1u);
    CHECK_EQ(h.latest_live()->id, "X1");
}

TEST(history_replay_does_not_delete_newer_message) {
    TopicHistory h;
    for (const auto& e : doc_sequence()) {
        h.apply(e);
    }
    // A new message reuses the sequence after it was deleted.
    CHECK(h.apply(msg("X4", 200, "job-7", "again")).kind == ApplyKind::Added);
    for (const auto& e : doc_sequence()) {
        h.apply(e);
    }
    h.apply(msg("X4", 200, "job-7", "again"));
    CHECK_EQ(h.live_count(), 2u);
    CHECK(!h.find("X4")->deleted);
}

TEST(history_control_event_time_guard) {
    TopicHistory h;
    h.apply(msg("new", 500, "s"));
    // A delete that predates the message (e.g. first seen during a replay) leaves it alone.
    h.apply(control(EventType::MessageDelete, "old-delete", 400, "s"));
    CHECK_EQ(h.live_count(), 1u);
}

TEST(history_out_of_order_update_is_superseded) {
    TopicHistory h;
    h.apply(msg("X3", 102, "job-7", "update"));
    const auto r = h.apply(msg("X2", 101, "job-7", "first"));
    CHECK(r.kind == ApplyKind::Superseded);
    CHECK(!r.is_new_message());
    CHECK_EQ(h.latest_live()->body, "update");
}

TEST(history_update_resets_read_state) {
    TopicHistory h;
    h.apply(msg("X2", 101, "job-7"));
    h.mark_all_read();
    CHECK_EQ(h.unread_count(), 0u);
    h.apply(msg("X3", 102, "job-7"));
    CHECK_EQ(h.unread_count(), 1u);
}

TEST(history_local_operations) {
    TopicHistory h;
    h.apply(msg("a", 1));
    h.apply(msg("b", 2));
    h.apply(msg("c", 3));
    CHECK(h.mark_read("a"));
    CHECK(!h.mark_read("a"));
    CHECK_EQ(h.unread_count(), 2u);
    CHECK(h.remove("b"));
    CHECK_EQ(h.live_count(), 2u);
    const auto live = h.live_newest_first();
    CHECK_EQ(live[0]->id, "c");
    CHECK_EQ(live[1]->id, "a");
    CHECK_EQ(h.clear(), 2u);
    CHECK_EQ(h.live_count(), 0u);
    // Cleared messages stay deduplicated.
    CHECK(h.apply(msg("c", 3)).kind == ApplyKind::Duplicate);
}

TEST(history_prune_by_age_and_count) {
    TopicHistory h;
    const UnixTime now = 1000000;
    h.apply(msg("old", now - 40 * 86400));
    for (int i = 0; i < 10; ++i) {
        h.apply(msg("m" + std::to_string(i), now - 100 + i));
    }
    h.apply(msg("dead", now - 50, "m0"));  // replaces m0, leaving a tombstone
    const auto dropped = h.prune(now, 30 * 86400, 5);
    CHECK_EQ(h.live_count(), 5u);
    CHECK(h.find("old") == nullptr);
    CHECK(h.find("dead") != nullptr);  // newest live messages survive
    CHECK(dropped >= 6u);
}

TEST(history_persistence_round_trip) {
    TopicHistory h;
    for (const auto& e : doc_sequence()) {
        h.apply(e);
    }
    auto m = msg("Z", 300, "", "with fields");
    m.title = "T";
    m.priority = 5;
    m.tags = {"warning"};
    Action action;
    action.type = ActionType::Http;
    action.label = "Go";
    action.url = "https://x";
    action.headers["A"] = "b";
    m.actions.push_back(action);
    m.attachment = Attachment{"a.png", "https://x/a.png", "image/png", 10, 20};
    h.apply(m);
    h.mark_read("Z");

    const auto text = encode_messages(h.messages(), h.control_ids());
    std::vector<Message> messages;
    std::deque<std::string> ids;
    std::string error;
    CHECK(decode_messages(text, messages, ids, error));
    TopicHistory restored;
    restored.set_messages(messages);
    restored.set_control_ids(ids);
    CHECK_EQ(restored.messages().size(), h.messages().size());
    CHECK_EQ(restored.live_count(), h.live_count());
    CHECK_EQ(restored.unread_count(), h.unread_count());
    const auto* z = restored.find("Z");
    CHECK(z != nullptr);
    if (z) {
        CHECK(z->read);
        CHECK_EQ(z->priority, 5);
        CHECK_EQ(z->actions.size(), 1u);
        CHECK_EQ(z->actions[0].headers.at("A"), "b");
        CHECK_EQ(z->attachment->size, 10);
    }
    // Control IDs survive, so a replay is still deduplicated after a restart.
    size_t changed = 0;
    for (const auto& e : doc_sequence()) {
        changed += restored.apply(e).changed;
    }
    CHECK_EQ(changed, 0u);
}
