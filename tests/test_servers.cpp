// SPDX-License-Identifier: MIT
// Server settings checks and settings value steps (Phase 6).

#include "test_harness.h"

#include "repository.h"
#include "servers.h"
#include "util.h"

#include <cstdlib>
#include <filesystem>

using namespace core;
namespace fs = std::filesystem;

namespace {

struct TempRoot {
    fs::path path;
    TempRoot() {
        std::string pattern = (fs::temp_directory_path() / "ntfyzero-servers-XXXXXX").string();
        path = ::mkdtemp(pattern.data());
    }
    ~TempRoot() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    StoragePaths paths() const { return {path / "config", path / "data"}; }
};

}  // namespace

TEST(step_choice_steps_and_clamps) {
    const std::vector<int> days{1, 7, 30, 90};
    CHECK_EQ(step_choice(days, 30, 1), 90);
    CHECK_EQ(step_choice(days, 30, -1), 7);
    CHECK_EQ(step_choice(days, 90, 1), 90);   // stops at the end
    CHECK_EQ(step_choice(days, 1, -1), 1);    // stops at the start
    CHECK_EQ(step_choice(days, 45, 1), 90);   // off-list value: from the choice below it
    CHECK_EQ(step_choice(days, 45, -1), 7);
    CHECK_EQ(step_choice(days, 0, 1), 7);     // below every choice: from the first
    CHECK_EQ(step_choice({}, 5, 1), 5);
}

TEST(validate_server_rules) {
    ServerConfig s;
    s.url = "not a url";
    CHECK(!validate_server(s).empty());
    s.url = "ntfy.example.com";
    CHECK(validate_server(s).empty());
    s.auth = AuthType::Basic;
    CHECK(!validate_server(s).empty());
    s.username = " alice ";
    CHECK(validate_server(s).empty());
    s.auth = AuthType::Token;
    CHECK(!validate_server(s).empty());
    s.token = "tk_abc";
    CHECK(validate_server(s).empty());
}

TEST(describe_auth_labels) {
    ServerConfig s;
    CHECK_EQ(describe_auth(s), "No login");
    s.auth = AuthType::Basic;
    s.username = "alice";
    CHECK_EQ(describe_auth(s), "User alice");
    s.auth = AuthType::Token;
    CHECK_EQ(describe_auth(s), "Access token");
}

TEST(server_test_topics_join_and_probe) {
    CHECK_EQ(server_test_topics({}), kServerProbeTopic);
    CHECK_EQ(server_test_topics({"a", "b"}), "a,b");
    CHECK_EQ(server_test_topics({"a", "bad topic", "c"}), "a,c");
    CHECK_EQ(server_test_topics({"a", "b", "c"}, 2), "a,b");
}

TEST(describe_server_check_outcomes) {
    CHECK(describe_server_check(true, 200, "", false, false).level == CheckLevel::Ok);
    CHECK(describe_server_check(true, 200, "", true, true).level == CheckLevel::Ok);
    const auto no_conn = describe_server_check(false, 0, "Could not resolve host", true, false);
    CHECK(no_conn.level == CheckLevel::Error);
    CHECK(no_conn.text.find("Could not resolve host") != std::string::npos);
    CHECK(describe_server_check(false, 401, "", true, true).level == CheckLevel::Error);
    CHECK(describe_server_check(false, 401, "", true, false).text == "This server needs a login");
    // 403 on the probe topic: reachable, login accepted; on real topics: an error.
    CHECK(describe_server_check(false, 403, "", true, true).level == CheckLevel::Warning);
    CHECK(describe_server_check(false, 403, "", false, true).level == CheckLevel::Error);
    CHECK(describe_server_check(false, 429, "", false, true).level == CheckLevel::Warning);
    // A web server that is not ntfy: a plain 404, or a 200 without {"success":true}.
    CHECK(describe_server_check(false, 404, "", true, false).level == CheckLevel::Error);
    CHECK(describe_server_check(false, 200, "unexpected", true, false).level == CheckLevel::Error);
    CHECK(describe_server_check(false, 500, "boom", false, true).text == "Server error 500: boom");
}

TEST(repo_default_server) {
    TempRoot root;
    model::Repository repo(root.paths());
    repo.load();
    std::string error;
    ServerConfig server;
    server.url = "https://self.example";
    CHECK(repo.save_server(server, "", error));
    CHECK(!repo.set_default_server("https://unknown.example"));
    CHECK(repo.set_default_server("https://self.example"));
    CHECK_EQ(repo.settings().app.default_server, "https://self.example");
    // The old default can now be removed; the new one cannot.
    CHECK(repo.remove_server("https://ntfy.sh", error));
    CHECK(!repo.remove_server("https://self.example", error));
    CHECK(repo.flush().empty());

    model::Repository reloaded(root.paths());
    CHECK(reloaded.load().empty());
    CHECK_EQ(reloaded.settings().app.default_server, "https://self.example");
    CHECK(reloaded.find_server("https://ntfy.sh") == nullptr);
}

TEST(repo_servers_with_topics) {
    TempRoot root;
    model::Repository repo(root.paths());
    repo.load();
    std::string error;
    repo.add_subscription("https://ntfy.sh", "b", "", error);
    repo.add_subscription("https://other.example", "x", "", error);
    repo.add_subscription("https://ntfy.sh", "a", "", error);
    const auto topics = repo.server_topics("https://ntfy.sh");
    CHECK_EQ(topics.size(), 2u);
    CHECK_EQ(topics[0], "b");  // display order
    CHECK_EQ(topics[1], "a");
    CHECK(repo.server_topics("https://none.example").empty());
}
