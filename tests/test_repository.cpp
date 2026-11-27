// SPDX-License-Identifier: MIT
// Repository: subscriptions, event application, since= markers and persistence.

#include "test_harness.h"

#include "repository.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace core;
using model::Repository;
using model::topic_key;
namespace fs = std::filesystem;

namespace {

struct TempRoot {
    fs::path path;
    TempRoot() {
        std::string pattern = (fs::temp_directory_path() / "ntfyzero-repo-XXXXXX").string();
        path = ::mkdtemp(pattern.data());
    }
    ~TempRoot() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    StoragePaths paths() const { return {path / "config", path / "data"}; }
};

Message event(const std::string& id, UnixTime time, const std::string& topic,
              EventType type = EventType::Message, const std::string& seq = "") {
    Message m;
    m.id = id;
    m.time = time;
    m.topic = topic;
    m.event = type;
    m.sequence_id = seq;
    m.body = "b-" + id;
    return m;
}

const std::string kServer = "https://ntfy.sh";

}  // namespace

TEST(repo_defaults_include_default_server) {
    TempRoot root;
    Repository repo(root.paths());
    CHECK(repo.load().empty());
    CHECK(repo.find_server(kServer) != nullptr);
    CHECK(repo.subscriptions().empty());
}

TEST(repo_add_subscription_validation) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    CHECK_EQ(repo.add_subscription("ntfy.sh", "alpha", "", error), topic_key(kServer, "alpha"));
    CHECK(repo.add_subscription("https://ntfy.sh/", "alpha", "", error).empty());
    CHECK_EQ(error, "Already subscribed");
    CHECK(repo.add_subscription(kServer, "bad topic", "", error).empty());
    CHECK(repo.add_subscription("ftp://x", "beta", "", error).empty());
    CHECK(!repo.add_subscription("https://self.example", "beta", "Beta", error).empty());
    CHECK(repo.find_server("https://self.example") != nullptr);
}

TEST(repo_replay_is_stored_but_not_returned) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    const auto key = repo.add_subscription(kServer, "alpha", "", error);
    auto fresh = repo.apply_events(kServer, {event("a", 10, "alpha"), event("b", 11, "alpha")}, true);
    CHECK(fresh.empty());
    CHECK_EQ(repo.unread_count(key), 2u);
    repo.mark_history_fetched(key, 100);
    fresh = repo.apply_events(kServer, {event("b", 11, "alpha"), event("c", 120, "alpha")}, false);
    CHECK_EQ(fresh.size(), 1u);
    CHECK_EQ(fresh[0].message.id, "c");
    // Events for unknown topics are ignored.
    CHECK(repo.apply_events(kServer, {event("z", 130, "other")}, false).empty());
}

TEST(repo_since_marker) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    const auto a = repo.add_subscription(kServer, "alpha", "", error);
    const auto b = repo.add_subscription(kServer, "beta", "", error);
    CHECK_EQ(repo.since_marker(kServer), "");
    CHECK(repo.stream_topics().empty());  // nothing fetched yet
    repo.mark_history_fetched(a, 500);
    CHECK_EQ(repo.since_marker(kServer), "500");
    repo.apply_events(kServer, {event("m1", 600, "alpha")}, false);
    CHECK_EQ(repo.since_marker(kServer), "m1");
    repo.mark_history_fetched(b, 700);  // newer fetch time, no ID: the ID still wins
    CHECK_EQ(repo.since_marker(kServer), "m1");
    repo.apply_events(kServer, {event("m2", 800, "beta")}, false);
    CHECK_EQ(repo.since_marker(kServer), "m2");
    CHECK_EQ(repo.stream_topics().at(kServer).size(), 2u);
    // Control events advance the marker too.
    repo.apply_events(kServer, {event("d1", 900, "alpha", EventType::MessageDelete, "m1")}, false);
    CHECK_EQ(repo.since_marker(kServer), "d1");
    CHECK_EQ(repo.unread_count(a), 0u);
}

TEST(repo_inbox_and_local_edits) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    const auto a = repo.add_subscription(kServer, "alpha", "", error);
    const auto b = repo.add_subscription(kServer, "beta", "", error);
    repo.apply_events(kServer, {event("a1", 10, "alpha"), event("b1", 20, "beta"),
                                event("a2", 30, "alpha")}, false);
    auto inbox = repo.inbox(10);
    CHECK_EQ(inbox.size(), 3u);
    CHECK_EQ(inbox[0].message->id, "a2");
    CHECK_EQ(inbox[1].key, b);
    CHECK_EQ(repo.inbox(2).size(), 2u);
    CHECK(repo.mark_read(a, "a1"));
    CHECK_EQ(repo.total_unread(), 2u);
    CHECK(repo.delete_message(a, "a2"));
    CHECK_EQ(repo.inbox(10).size(), 2u);
    CHECK_EQ(repo.mark_all_read(""), 1u);
    CHECK_EQ(repo.clear_topic(b), 1u);
    CHECK_EQ(repo.inbox(10).size(), 1u);
}

TEST(repo_update_and_move_subscription) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    const auto a = repo.add_subscription(kServer, "alpha", "", error);
    repo.add_subscription(kServer, "beta", "", error);
    const auto c = repo.add_subscription(kServer, "gamma", "", error);
    TopicAlertOverrides overrides;
    overrides.min_priority = 4;
    repo.set_alert_overrides(a, overrides);
    CHECK_EQ(repo.update_subscription(a, kServer, "alpha", "Alpha", error), a);
    CHECK_EQ(repo.find_subscription(a)->label(), "Alpha");
    const auto renamed = repo.update_subscription(a, kServer, "alpha2", "Alpha", error);
    CHECK_EQ(renamed, topic_key(kServer, "alpha2"));
    CHECK_EQ(repo.subscriptions()[0].topic, "alpha2");  // position kept
    CHECK_EQ(*repo.subscriptions()[0].alerts.min_priority, 4);  // overrides kept
    CHECK(repo.find_subscription(a) == nullptr);
    repo.move_subscription(c, -5);
    CHECK_EQ(repo.subscriptions()[0].topic, "gamma");
    repo.remove_subscription(c);
    CHECK_EQ(repo.subscriptions().size(), 2u);
}

TEST(repo_servers) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    ServerConfig server;
    server.url = "self.example/";
    server.auth = AuthType::Basic;
    server.username = "u";
    CHECK(repo.save_server(server, "", error));
    CHECK(repo.find_server("https://self.example") != nullptr);
    const auto key = repo.add_subscription("https://self.example", "t", "", error);
    CHECK(!repo.remove_server("https://self.example", error));
    server.url = "https://new.example";
    CHECK(repo.save_server(server, "https://self.example", error));
    CHECK(repo.find_server("https://self.example") == nullptr);
    CHECK(repo.find_subscription(topic_key("https://new.example", "t")) != nullptr);
    CHECK(repo.find_subscription(key) == nullptr);
    CHECK(!repo.remove_server(kServer, error));  // default server
}

TEST(repo_persistence_across_restart) {
    TempRoot root;
    std::string key;
    {
        Repository repo(root.paths());
        repo.load();
        std::string error;
        key = repo.add_subscription(kServer, "alpha", "Alpha", error);
        repo.mark_history_fetched(key, 50);
        repo.apply_events(kServer, {event("a1", 60, "alpha"), event("a2", 70, "alpha")}, false);
        repo.mark_read(key, "a1");
        repo.settings().app.dark_mode = true;
        repo.mark_settings_dirty();
        CHECK(repo.flush().empty());
    }
    Repository repo(root.paths());
    CHECK(repo.load().empty());
    CHECK(repo.settings().app.dark_mode);
    CHECK_EQ(repo.subscriptions().size(), 1u);
    CHECK_EQ(repo.find_subscription(key)->label(), "Alpha");
    CHECK_EQ(repo.since_marker(kServer), "a2");
    CHECK_EQ(repo.unread_count(key), 1u);
    CHECK_EQ(repo.history(key)->live_count(), 2u);
}

TEST(repo_prune_uses_settings) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    repo.settings().app.retention_days = 1;
    std::string error;
    const auto key = repo.add_subscription(kServer, "alpha", "", error);
    repo.apply_events(kServer, {event("old", 1000, "alpha"), event("new", 200000, "alpha")}, false);
    repo.prune(200000 + 3600);
    CHECK_EQ(repo.history(key)->live_count(), 1u);
}

TEST(repo_prune_attachments_keeps_live_messages_only) {
    TempRoot root;
    Repository repo(root.paths());
    repo.load();
    std::string error;
    const auto key = repo.add_subscription(kServer, "alpha", "", error);
    repo.mark_history_fetched(key, 1);
    auto with_file = event("a", 10, "alpha");
    with_file.attachment = Attachment{"a.png", "https://ntfy.sh/file/a.png", "image/png", 10, 0};
    auto deleted = event("b", 11, "alpha");
    deleted.attachment = with_file.attachment;
    repo.apply_events(kServer, {with_file, deleted}, false);
    CHECK(repo.delete_message(key, "b"));

    const auto keep = repo.attachment_path(key, "a");
    const auto gone = repo.attachment_path(key, "b");
    const auto stray = keep.parent_path() / "0123456789abcdef";
    const auto partial = fs::path(keep.string() + ".part");
    fs::create_directories(keep.parent_path());
    for (const auto& path : {keep, gone, stray, partial}) {
        std::ofstream(path) << "x";
    }
    CHECK(keep != gone);
    CHECK_EQ(repo.prune_attachments(), 2u);
    CHECK(fs::exists(keep));
    CHECK(fs::exists(partial));  // a recent partial download of a live message stays
    CHECK(!fs::exists(gone));
    CHECK(!fs::exists(stray));
}
