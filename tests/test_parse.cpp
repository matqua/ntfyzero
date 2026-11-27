// SPDX-License-Identifier: MIT
// NDJSON event parsing, including the worked examples in reference/ntfy/subscribe/api.md.

#include "test_harness.h"

#include "json_codec.h"
#include "util.h"

#include <string>
#include <vector>

using namespace core;

TEST(parse_open_event) {
    auto r = parse_event(R"({"id":"SLiKI64DOt","time":1635528757,"event":"open","topic":"mytopic"})");
    CHECK(r.ok);
    CHECK(r.event.event == EventType::Open);
    CHECK_EQ(r.event.id, "SLiKI64DOt");
    CHECK_EQ(r.event.time, 1635528757);
    CHECK_EQ(r.event.topic, "mytopic");
}

TEST(parse_keepalive_event) {
    auto r = parse_event(R"({"id":"DGUDShMCsc","time":1635528787,"event":"keepalive","topic":"mytopic"})");
    CHECK(r.ok);
    CHECK(r.event.event == EventType::Keepalive);
    CHECK(!is_persisted_event(r.event.event));
}

TEST(parse_message_event_simple) {
    auto r = parse_event(
        R"({"id":"hwQ2YpKdmg","time":1635528741,"event":"message","topic":"mytopic","message":"Disk full"})");
    CHECK(r.ok);
    CHECK(r.event.event == EventType::Message);
    CHECK_EQ(r.event.body, "Disk full");
    CHECK_EQ(r.event.priority, 3);
    CHECK_EQ(r.event.effective_sequence_id(), "hwQ2YpKdmg");
    CHECK(!r.event.attachment.has_value());
}

TEST(parse_api_doc_notification_message) {
    const char* line = R"({
        "id": "sPs71M8A2T", "time": 1643935928, "expires": 1643936928, "event": "message",
        "topic": "mytopic", "priority": 5, "tags": ["warning", "skull"],
        "click": "https://homecam.mynet.lan/incident/1234",
        "attachment": {"name": "camera.jpg", "type": "image/png", "size": 33848,
                       "expires": 1643946728, "url": "https://ntfy.sh/file/sPs71M8A2T.png"},
        "title": "Unauthorized access detected",
        "message": "Movement detected in the yard. You better go check"})";
    auto r = parse_event(line);
    CHECK(r.ok);
    const auto& m = r.event;
    CHECK_EQ(m.id, "sPs71M8A2T");
    CHECK_EQ(m.expires, 1643936928);
    CHECK_EQ(m.priority, 5);
    CHECK_EQ(m.tags.size(), 2u);
    CHECK_EQ(m.tags[1], "skull");
    CHECK_EQ(m.click, "https://homecam.mynet.lan/incident/1234");
    CHECK(m.attachment.has_value());
    CHECK_EQ(m.attachment->name, "camera.jpg");
    CHECK_EQ(m.attachment->type, "image/png");
    CHECK_EQ(m.attachment->size, 33848);
    CHECK_EQ(m.attachment->expires, 1643946728);
    CHECK_EQ(m.attachment->url, "https://ntfy.sh/file/sPs71M8A2T.png");
    CHECK_EQ(m.title, "Unauthorized access detected");
}

TEST(parse_api_doc_minimal_message) {
    auto r = parse_event(
        R"({"id":"wze9zgqK41","time":1638542110,"expires":1638543112,"event":"message","topic":"phil_alerts","message":"Remote access to phils-laptop detected. Act right away."})");
    CHECK(r.ok);
    CHECK_EQ(r.event.topic, "phil_alerts");
    CHECK_EQ(r.event.title, "");
    CHECK_EQ(r.event.priority, 3);
}

TEST(parse_api_doc_poll_request) {
    auto r = parse_event(
        R"({"id":"371sevb0pD","time":1638542275,"event":"poll_request","topic":"phil_alerts"})");
    CHECK(r.ok);
    CHECK(r.event.event == EventType::PollRequest);
    CHECK(!is_persisted_event(r.event.event));
}

TEST(parse_api_doc_multi_topic_open) {
    auto r = parse_event(
        R"({"id":"0OkXIryH3H","time":1637182619,"event":"open","topic":"mytopic1,mytopic2,mytopic3"})");
    CHECK(r.ok);
    CHECK_EQ(split_list(r.event.topic).size(), 3u);
}

TEST(parse_api_doc_filter_example) {
    auto r = parse_event(R"({"id":"X3Uzz9O1sM","time":1640122674,"event":"message","topic":"alerts","priority":4,
  "tags":["error", "zfs-error"], "message":"ZFS pool corruption detected"})");
    CHECK(r.ok);
    CHECK_EQ(r.event.priority, 4);
    CHECK_EQ(r.event.tags[0], "error");
}

TEST(parse_protocol_doc_wire_message) {
    const char* line = R"({"id":"Xk3pQ9mZr2Lw","sequence_id":"nightly-backup","time":1764072000,
      "expires":1764115200,"event":"message","topic":"backups-alerts","title":"Backup failed",
      "message":"rsync exited with code 23 on db-replica","priority":4,"tags":["warning","floppy_disk"],
      "click":"https://example.com/backups/2026-11-25",
      "actions":[{"id":"a1B2c3D4e5","action":"view","label":"Open log","url":"https://example.com/log/123","clear":false}],
      "attachment":{"name":"backup.log","type":"text/plain; charset=utf-8","size":18234,"expires":1764082800,
      "url":"https://ntfy.example.com/file/Xk3pQ9mZr2Lw.txt"},"content_type":"text/markdown"})";
    auto r = parse_event(line);
    CHECK(r.ok);
    CHECK_EQ(r.event.effective_sequence_id(), "nightly-backup");
    CHECK_EQ(r.event.actions.size(), 1u);
    CHECK(r.event.actions[0].type == ActionType::View);
    CHECK_EQ(r.event.actions[0].label, "Open log");
    CHECK(r.event.is_markdown());
}

TEST(parse_message_delete_and_clear) {
    auto d = parse_event(
        R"({"id":"D1","time":100,"event":"message_delete","topic":"t","sequence_id":"job-7"})");
    CHECK(d.ok);
    CHECK(d.event.event == EventType::MessageDelete);
    CHECK_EQ(d.event.effective_sequence_id(), "job-7");
    auto c = parse_event(
        R"({"id":"C1","time":100,"event":"message_clear","topic":"t","sequence_id":"job-7"})");
    CHECK(c.ok);
    CHECK(c.event.event == EventType::MessageClear);
}

TEST(parse_http_action_fields) {
    auto r = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","message":"m","actions":[
        {"id":"x","action":"http","label":"Close door","url":"https://api.example/door","method":"PUT",
         "headers":{"Authorization":"Bearer z","X-Num":5},"body":"{\"open\":false}","clear":true},
        {"action":"copy","label":"Copy code","value":"123456"},
        {"action":"broadcast","label":"B","extras":{"a":"b"}},
        {"action":"view","label":"V","url":"https://x"}]})");
    CHECK(r.ok);
    CHECK_EQ(r.event.actions.size(), 3u);  // max 3
    const auto& http = r.event.actions[0];
    CHECK(http.type == ActionType::Http);
    CHECK_EQ(http.effective_method(), "PUT");
    CHECK_EQ(http.headers.size(), 1u);  // the numeric header is dropped
    CHECK_EQ(http.headers.at("Authorization"), "Bearer z");
    CHECK_EQ(http.body, "{\"open\":false}");
    CHECK(http.clear);
    CHECK(r.event.actions[1].type == ActionType::Copy);
    CHECK_EQ(r.event.actions[1].value, "123456");
    CHECK(r.event.actions[2].type == ActionType::Broadcast);
}

TEST(parse_http_action_default_method_is_post) {
    Action a;
    a.type = ActionType::Http;
    CHECK_EQ(a.effective_method(), "POST");
}

TEST(parse_priority_defaults) {
    auto zero = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","priority":0})");
    CHECK_EQ(zero.event.priority, 3);
    auto big = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","priority":9})");
    CHECK_EQ(big.event.priority, 3);
    auto text = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","priority":"5"})");
    CHECK(text.ok);
    CHECK_EQ(text.event.priority, 3);
    auto one = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","priority":1})");
    CHECK_EQ(one.event.priority, 1);
}

TEST(parse_malformed_input) {
    CHECK(!parse_event("").ok);
    CHECK(!parse_event("   ").ok);
    CHECK(!parse_event("{not json").ok);
    CHECK(!parse_event(R"({"id":"a","time":1,"event":"message")").ok);  // truncated
    CHECK(!parse_event("[1,2,3]").ok);
    CHECK(!parse_event("\"text\"").ok);
    CHECK(!parse_event(R"({"id":"a","time":1,"topic":"t"})").ok);  // no event
    CHECK(!parse_event(R"({"time":1,"event":"message","topic":"t"})").ok);  // no id
    CHECK(!parse_event(R"({"id":"a","time":1,"event":"message"})").ok);  // no topic
}

TEST(parse_wrong_types_fall_back) {
    auto r = parse_event(R"({"id":"a","time":"yesterday","event":"message","topic":"t","title":7,
        "message":["x"],"tags":"warning","actions":{"a":1},"attachment":"file","click":false})");
    CHECK(r.ok);
    CHECK_EQ(r.event.time, 0);
    CHECK_EQ(r.event.title, "");
    CHECK_EQ(r.event.body, "");
    CHECK(r.event.tags.empty());
    CHECK(r.event.actions.empty());
    CHECK(!r.event.attachment.has_value());
    CHECK_EQ(r.event.click, "");
}

TEST(parse_unknown_event_and_fields) {
    auto r = parse_event(R"({"id":"a","time":1,"event":"future_event","topic":"t","new_field":{"x":1}})");
    CHECK(r.ok);
    CHECK(r.event.event == EventType::Unknown);
    auto m = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","message":"hi","future":[1]})");
    CHECK(m.ok);
    CHECK_EQ(m.event.body, "hi");
}

TEST(parse_crlf_and_whitespace) {
    auto r = parse_event("{\"id\":\"a\",\"time\":1,\"event\":\"keepalive\",\"topic\":\"t\"}\r\n");
    CHECK(r.ok);
}

TEST(parse_base64_body_display) {
    auto r = parse_event(R"({"id":"a","time":1,"event":"message","topic":"t","message":"aGVsbG8=","encoding":"base64"})");
    CHECK(r.ok);
    CHECK_EQ(display_body(r.event), "hello");
    Message binary;
    binary.body = std::string("\xff\xfe\x00", 3);
    CHECK_EQ(display_body(binary).rfind("[binary message", 0), 0u);
}

TEST(line_splitter_chunks) {
    LineSplitter splitter;
    std::vector<std::string> lines;
    auto collect = [&](std::string_view line) { lines.emplace_back(line); };
    splitter.feed("{\"a\":1}\n{\"b\"", collect);
    CHECK_EQ(lines.size(), 1u);
    splitter.feed(":2}\r\n\n", collect);
    CHECK_EQ(lines.size(), 2u);
    CHECK_EQ(lines[1], "{\"b\":2}");
    splitter.feed("{\"c\":3}", collect);
    CHECK_EQ(lines.size(), 2u);
    CHECK_EQ(splitter.pending_bytes(), 7u);
    splitter.feed("\n", collect);
    CHECK_EQ(lines.size(), 3u);
}

TEST(line_splitter_byte_by_byte) {
    LineSplitter splitter;
    std::vector<std::string> lines;
    const std::string stream = "one\ntwo\r\nthree\n";
    for (char c : stream) {
        splitter.feed(std::string_view(&c, 1), [&](std::string_view l) { lines.emplace_back(l); });
    }
    CHECK_EQ(lines.size(), 3u);
    CHECK_EQ(lines[2], "three");
}

TEST(line_splitter_drops_overlong_lines) {
    LineSplitter splitter(8);
    std::vector<std::string> lines;
    auto collect = [&](std::string_view line) { lines.emplace_back(line); };
    splitter.feed("short\n0123456789abcdef", collect);
    splitter.feed("more\nok\n", collect);
    CHECK_EQ(lines.size(), 2u);
    CHECK_EQ(lines[0], "short");
    CHECK_EQ(lines[1], "ok");
    CHECK_EQ(splitter.dropped_lines(), 1u);
}
