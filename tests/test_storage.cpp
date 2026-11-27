// SPDX-License-Identifier: MIT
// Stores, atomic writes and helpers.

#include "test_harness.h"

#include "json_codec.h"
#include "storage.h"
#include "util.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <sys/stat.h>
#include <unistd.h>

using namespace core;
namespace fs = std::filesystem;

namespace {

struct TempDir {
    fs::path path;
    TempDir() {
        std::string pattern = (fs::temp_directory_path() / "ntfyzero-test-XXXXXX").string();
        path = ::mkdtemp(pattern.data());
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

Storage make_storage(const TempDir& dir) {
    return Storage(StoragePaths{dir.path / "config" / "ntfyzero", dir.path / "data" / "ntfyzero"});
}

unsigned file_mode(const fs::path& path) {
    struct stat st {};
    ::stat(path.c_str(), &st);
    return st.st_mode & 0777U;
}

}  // namespace

TEST(storage_missing_files_use_defaults) {
    TempDir dir;
    auto storage = make_storage(dir);
    Settings settings;
    std::string error;
    CHECK(storage.load_settings(settings, error) == LoadStatus::Missing);
    CHECK_EQ(settings.app.default_server, "https://ntfy.sh");
    std::vector<ServerConfig> servers;
    CHECK(storage.load_servers(servers, error) == LoadStatus::Missing);
    std::vector<Subscription> subs;
    CHECK(storage.load_subscriptions(subs, error) == LoadStatus::Missing);
}

TEST(storage_settings_round_trip_and_mode) {
    TempDir dir;
    auto storage = make_storage(dir);
    Settings s;
    s.app.dark_mode = true;
    s.app.retention_days = 7;
    s.app.text_size = 2;
    s.alerts.min_priority = 4;
    s.alerts.quiet_hours = {true, 60, 120};
    s.alerts.priority_tones.high = "ping";
    std::string error;
    CHECK(storage.save_settings(s, error));
    CHECK_EQ(file_mode(storage.paths().settings_file()), 0600u);
    CHECK_EQ(file_mode(storage.paths().config_dir), 0700u);
    CHECK(!fs::exists(storage.paths().settings_file().string() + ".tmp"));
    Settings loaded;
    CHECK(storage.load_settings(loaded, error) == LoadStatus::Loaded);
    CHECK(loaded.app.dark_mode);
    CHECK_EQ(loaded.app.retention_days, 7);
    CHECK_EQ(loaded.app.text_size, 2);
    CHECK_EQ(loaded.alerts.min_priority, 4);
    CHECK(loaded.alerts.quiet_hours.enabled);
    CHECK_EQ(loaded.alerts.quiet_hours.end_minute, 120);
    CHECK_EQ(loaded.alerts.priority_tones.high, "ping");
}

TEST(storage_servers_round_trip) {
    TempDir dir;
    auto storage = make_storage(dir);
    std::vector<ServerConfig> servers(2);
    servers[0].url = "https://ntfy.sh";
    servers[1].url = "https://ntfy.example.com";
    servers[1].auth = AuthType::Token;
    servers[1].token = "tk_abc";
    servers[1].verify_tls = false;
    std::string error;
    CHECK(storage.save_servers(servers, error));
    CHECK_EQ(file_mode(storage.paths().servers_file()), 0600u);
    std::vector<ServerConfig> loaded;
    CHECK(storage.load_servers(loaded, error) == LoadStatus::Loaded);
    CHECK_EQ(loaded.size(), 2u);
    CHECK(loaded[1].auth == AuthType::Token);
    CHECK_EQ(loaded[1].token, "tk_abc");
    CHECK(!loaded[1].verify_tls);
}

TEST(storage_subscriptions_round_trip) {
    TempDir dir;
    auto storage = make_storage(dir);
    std::vector<Subscription> subs(2);
    subs[0].server = "https://ntfy.sh";
    subs[0].topic = "alpha";
    subs[0].last_id = "abc";
    subs[0].last_time = 1234;
    subs[0].history_fetched = true;
    subs[1].server = "https://ntfy.sh";
    subs[1].topic = "beta";
    subs[1].display_name = "Beta";
    subs[1].alerts.min_priority = 3;
    subs[1].alerts.muted_until = kMutedForever;
    subs[1].alerts.sound = SoundChoice{true, "bell"};
    subs[1].alerts.priority_tones = PriorityTones{"a", "b", "c"};
    subs[1].alerts.popup = false;
    std::string error;
    CHECK(storage.save_subscriptions(subs, error));
    std::vector<Subscription> loaded;
    CHECK(storage.load_subscriptions(loaded, error) == LoadStatus::Loaded);
    CHECK_EQ(loaded.size(), 2u);
    CHECK_EQ(loaded[0].last_id, "abc");
    CHECK_EQ(loaded[0].last_time, 1234);
    CHECK(loaded[0].history_fetched);
    CHECK(!loaded[0].alerts.has_overrides());
    CHECK_EQ(loaded[1].label(), "Beta");
    CHECK_EQ(*loaded[1].alerts.min_priority, 3);
    CHECK_EQ(loaded[1].alerts.muted_until, kMutedForever);
    CHECK(loaded[1].alerts.sound == (SoundChoice{true, "bell"}));
    CHECK(loaded[1].alerts.priority_tones == (PriorityTones{"a", "b", "c"}));
    CHECK(!*loaded[1].alerts.popup);
    CHECK(!loaded[1].alerts.flash.has_value());
}

TEST(storage_history_round_trip_and_remove) {
    TempDir dir;
    auto storage = make_storage(dir);
    TopicHistory h;
    Message m;
    m.id = "a";
    m.time = 5;
    m.event = EventType::Message;
    m.topic = "alpha";
    h.apply(m);
    std::string error;
    CHECK(storage.save_history("https://ntfy.sh", "alpha", h, error));
    const auto file = storage.paths().messages_file("https://ntfy.sh", "alpha");
    CHECK(fs::exists(file));
    CHECK_EQ(file_mode(file), 0600u);
    TopicHistory loaded;
    CHECK(storage.load_history("https://ntfy.sh", "alpha", loaded, error) == LoadStatus::Loaded);
    CHECK_EQ(loaded.live_count(), 1u);
    // Same topic on another server is a different file.
    CHECK(storage.paths().messages_file("https://other", "alpha") != file);
    storage.remove_history("https://ntfy.sh", "alpha");
    CHECK(!fs::exists(file));
}

TEST(storage_invalid_files_report_errors) {
    TempDir dir;
    auto storage = make_storage(dir);
    std::string error;
    CHECK(atomic_write_file(storage.paths().settings_file(), "{broken", error));
    Settings s;
    s.app.retention_days = 9;
    CHECK(storage.load_settings(s, error) == LoadStatus::Invalid);
    CHECK(!error.empty());
    CHECK_EQ(s.app.retention_days, 9);  // untouched
    CHECK(atomic_write_file(storage.paths().servers_file(), "[]", error));
    std::vector<ServerConfig> servers;
    CHECK(storage.load_servers(servers, error) == LoadStatus::Invalid);
}

TEST(storage_settings_values_are_clamped) {
    Settings s;
    std::string error;
    CHECK(decode_settings(R"({"app":{"retention_days":-4,"text_size":9},"alerts":{"min_priority":9,
        "volume":300,"quiet_hours":{"start_minute":5000}}})", s, error));
    CHECK_EQ(s.app.retention_days, 1);
    CHECK_EQ(s.app.text_size, kMaxTextSize);
    CHECK_EQ(s.alerts.min_priority, 5);
    CHECK_EQ(s.alerts.volume, 100);
    CHECK_EQ(s.alerts.quiet_hours.start_minute, 1439);
}

TEST(storage_path_from_environment) {
    const char* old_config = std::getenv("XDG_CONFIG_HOME");
    const std::string saved = old_config ? old_config : "";
    ::setenv("XDG_CONFIG_HOME", "/custom/config", 1);
    CHECK(StoragePaths::from_environment().config_dir == fs::path("/custom/config/ntfyzero"));
    ::setenv("XDG_CONFIG_HOME", "relative", 1);  // ignored: must be absolute
    CHECK(StoragePaths::from_environment().config_dir.is_absolute());
    if (old_config) {
        ::setenv("XDG_CONFIG_HOME", saved.c_str(), 1);
    } else {
        ::unsetenv("XDG_CONFIG_HOME");
    }
}

TEST(util_normalize_server_url) {
    CHECK_EQ(normalize_server_url("ntfy.sh"), "https://ntfy.sh");
    CHECK_EQ(normalize_server_url(" https://NTFY.sh/ "), "https://ntfy.sh");
    CHECK_EQ(normalize_server_url("http://Host:8080/path//"), "http://host:8080/path");
    CHECK_EQ(normalize_server_url("ftp://x"), "");
    CHECK_EQ(normalize_server_url(""), "");
    CHECK_EQ(normalize_server_url("https://"), "");
    CHECK_EQ(normalize_server_url("https://a b"), "");
    CHECK_EQ(normalize_server_url("https://user@host"), "");
    CHECK_EQ(server_display_name("https://ntfy.sh"), "ntfy.sh");
}

TEST(util_topic_validation) {
    CHECK(is_valid_topic("my_topic-1"));
    CHECK(!is_valid_topic(""));
    CHECK(!is_valid_topic("a/b"));
    CHECK(!is_valid_topic("a,b"));
    CHECK(!is_valid_topic(std::string(65, 'a')));
    CHECK(is_valid_topic(std::string(64, 'a')));
}

TEST(util_base64_and_auth) {
    CHECK_EQ(base64_encode(""), "");
    CHECK_EQ(base64_encode("f"), "Zg==");
    CHECK_EQ(base64_encode("fo"), "Zm8=");
    CHECK_EQ(base64_encode("foo"), "Zm9v");
    // Example from the ntfy docs.
    CHECK_EQ(base64_encode("testuser:fakepassword"), "dGVzdHVzZXI6ZmFrZXBhc3N3b3Jk");
    std::string out;
    CHECK(base64_decode("Zm9vYg", out));
    CHECK_EQ(out, "foob");
    CHECK(!base64_decode("Zm9v!", out));
    ServerConfig s;
    CHECK_EQ(authorization_header(s), "");
    s.auth = AuthType::Basic;
    s.username = "testuser";
    s.password = "fakepassword";
    CHECK_EQ(authorization_header(s), "Basic dGVzdHVzZXI6ZmFrZXBhc3N3b3Jk");
    s.auth = AuthType::Token;
    s.token = "tk_AgQdq7mVBoFD37zQVN29RhuMzNIz2";
    CHECK_EQ(authorization_header(s), "Bearer tk_AgQdq7mVBoFD37zQVN29RhuMzNIz2");
}

TEST(util_text_helpers) {
    CHECK(is_valid_utf8("plain"));
    CHECK(is_valid_utf8("caf\xc3\xa9"));
    CHECK(!is_valid_utf8("\xc3"));
    CHECK(!is_valid_utf8("\xc0\xaf"));  // overlong
    CHECK_EQ(first_line("\n\n  hello \nworld"), "hello");
    CHECK_EQ(split_list(" a, b,,c ").size(), 3u);
    CHECK_EQ(format_size(512), "512 B");
    CHECK_EQ(format_size(1536), "1.5 KB");
    CHECK_EQ(url_encode("a b&c"), "a%20b%26c");
    CHECK_EQ(stable_hash_hex("https://ntfy.sh").size(), 16u);
    CHECK_EQ(stable_hash_hex("x"), stable_hash_hex("x"));
}
