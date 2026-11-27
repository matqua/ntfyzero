// SPDX-License-Identifier: MIT
// Command-line test tool for the ntfyzero network layer. Not installed by the package.
//
//   ntfyzero-cli subscribe [options] <topic>[,<topic>...]
//   ntfyzero-cli poll      [options] [--since <marker>] <topic>
//   ntfyzero-cli publish   [options] [--title T] [--priority N] [--tags a,b] <topic> <message>
//   ntfyzero-cli auth      [options] <topic>
//   ntfyzero-cli selftest  [--server URL]
//
// Options: --server URL (default https://ntfy.sh), --user USER:PASS, --token TOKEN, --insecure

#include "http.h"
#include "net_service.h"
#include "topic_history.h"
#include "util.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

std::atomic<bool> g_interrupted{false};

void on_signal(int) {
    g_interrupted = true;
}

struct Options {
    core::ServerConfig server;
    std::string since;
    std::string title;
    int priority{3};
    std::vector<std::string> tags;
    std::vector<std::string> positional;
};

bool parse_options(int argc, char** argv, int first, Options& options) {
    options.server.url = "https://ntfy.sh";
    for (int i = first; i < argc; ++i) {
        const std::string arg = argv[i];
        auto next = [&](std::string& out) {
            if (i + 1 >= argc) {
                std::cerr << arg << " needs a value\n";
                return false;
            }
            out = argv[++i];
            return true;
        };
        std::string value;
        if (arg == "--server") {
            if (!next(value)) return false;
            options.server.url = core::normalize_server_url(value);
            if (options.server.url.empty()) {
                std::cerr << "invalid server URL\n";
                return false;
            }
        } else if (arg == "--user") {
            if (!next(value)) return false;
            const auto colon = value.find(':');
            options.server.auth = core::AuthType::Basic;
            options.server.username = value.substr(0, colon);
            options.server.password = colon == std::string::npos ? "" : value.substr(colon + 1);
        } else if (arg == "--token") {
            if (!next(value)) return false;
            options.server.auth = core::AuthType::Token;
            options.server.token = value;
        } else if (arg == "--insecure") {
            options.server.verify_tls = false;
        } else if (arg == "--since") {
            if (!next(options.since)) return false;
        } else if (arg == "--title") {
            if (!next(options.title)) return false;
        } else if (arg == "--priority") {
            if (!next(value)) return false;
            options.priority = std::atoi(value.c_str());
        } else if (arg == "--tags") {
            if (!next(value)) return false;
            options.tags = core::split_list(value);
        } else {
            options.positional.push_back(arg);
        }
    }
    return true;
}

void print_event(const core::Message& m) {
    std::printf("%-14s id=%s time=%lld topic=%s", core::event_type_name(m.event), m.id.c_str(),
                static_cast<long long>(m.time), m.topic.c_str());
    if (!m.sequence_id.empty()) std::printf(" seq=%s", m.sequence_id.c_str());
    if (m.event == core::EventType::Message) {
        std::printf(" prio=%d", m.priority);
        if (!m.title.empty()) std::printf(" title=\"%s\"", m.title.c_str());
        std::printf(" message=\"%s\"", core::display_body(m).c_str());
        for (const auto& tag : m.tags) std::printf(" #%s", tag.c_str());
        for (const auto& a : m.actions)
            std::printf(" [action %s \"%s\"]", core::action_type_name(a.type), a.label.c_str());
        if (m.attachment) std::printf(" [attachment %s]", m.attachment->name.c_str());
    }
    std::printf("\n");
    std::fflush(stdout);
}

void print_net_event(const net::NetEvent& e) {
    switch (e.kind) {
        case net::NetEventKind::Connection:
            std::printf("[%s] %s", e.server.c_str(), net::connection_state_name(e.state));
            if (!e.error.empty()) std::printf(" (%s)", e.error.c_str());
            if (e.retry_in_seconds) std::printf(" retry in %ds", e.retry_in_seconds);
            std::printf("\n");
            break;
        case net::NetEventKind::Event:
            print_event(e.event);
            break;
        default:
            break;
    }
    std::fflush(stdout);
}

// Waits for a result event with the given request ID, printing everything else.
bool wait_for_request(net::NetService& service, uint64_t id, net::NetEvent& out, int seconds) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < deadline && !g_interrupted) {
        for (auto& e : service.drain()) {
            if (e.request_id == id && e.kind != net::NetEventKind::Connection &&
                e.kind != net::NetEventKind::Event) {
                out = std::move(e);
                return true;
            }
            print_net_event(e);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

int cmd_subscribe(const Options& o) {
    if (o.positional.size() != 1) {
        std::cerr << "usage: subscribe [options] <topic>[,<topic>...]\n";
        return 2;
    }
    auto topics = core::split_list(o.positional[0]);
    net::NetService service;
    service.set_subscriptions({{o.server, topics, o.since}});
    while (!g_interrupted) {
        for (const auto& e : service.drain()) {
            print_net_event(e);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return 0;
}

int cmd_poll(const Options& o) {
    if (o.positional.size() != 1) {
        std::cerr << "usage: poll [options] [--since marker] <topic>\n";
        return 2;
    }
    net::NetService service;
    net::NetEvent result;
    const auto id = service.poll(o.server, o.positional[0], o.since.empty() ? "all" : o.since);
    if (!wait_for_request(service, id, result, 90)) {
        std::cerr << "timed out\n";
        return 1;
    }
    if (!result.ok) {
        std::cerr << "poll failed: " << result.error << "\n";
        return 1;
    }
    for (const auto& e : result.events) print_event(e);
    if (result.truncated) std::printf("(older messages were truncated by the server)\n");
    return 0;
}

int cmd_publish(const Options& o) {
    if (o.positional.size() != 2) {
        std::cerr << "usage: publish [options] <topic> <message>\n";
        return 2;
    }
    net::NetService service;
    net::NetEvent result;
    const auto id = service.publish(
        o.server, {o.positional[0], o.positional[1], o.title, o.priority, o.tags});
    if (!wait_for_request(service, id, result, 30)) {
        std::cerr << "timed out\n";
        return 1;
    }
    if (!result.ok) {
        std::cerr << "publish failed: " << result.error << "\n";
        return 1;
    }
    std::printf("published id=%s\n", result.event.id.c_str());
    return 0;
}

int cmd_auth(const Options& o) {
    if (o.positional.size() != 1) {
        std::cerr << "usage: auth [options] <topic>\n";
        return 2;
    }
    net::NetService service;
    net::NetEvent result;
    const auto id = service.check_auth(o.server, o.positional[0]);
    if (!wait_for_request(service, id, result, 30)) {
        std::cerr << "timed out\n";
        return 1;
    }
    std::printf("%s%s\n", result.ok ? "readable" : "not readable: ", result.error.c_str());
    return result.ok ? 0 : 1;
}

// --- selftest: the Phase 2 acceptance checks against a live server -------------------------

struct Selftest {
    net::NetService& service;
    core::TopicHistory history;
    std::vector<net::ConnectionState> states;
    int new_messages{0};
    int duplicates{0};
    int failures{0};

    void pump() {
        for (auto& e : service.drain()) {
            print_net_event(e);
            if (e.kind == net::NetEventKind::Connection) {
                states.push_back(e.state);
            } else if (e.kind == net::NetEventKind::Event) {
                const auto r = history.apply(e.event);
                if (r.is_new_message()) ++new_messages;
                if (r.kind == core::ApplyKind::Duplicate) ++duplicates;
            }
        }
    }

    bool wait_until(const std::function<bool()>& condition, int seconds) {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (std::chrono::steady_clock::now() < deadline && !g_interrupted) {
            pump();
            if (condition()) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        pump();
        return condition();
    }

    bool has_state(net::ConnectionState state, size_t from = 0) const {
        for (size_t i = from; i < states.size(); ++i) {
            if (states[i] == state) return true;
        }
        return false;
    }

    bool has_body(const std::string& body) const {
        for (const auto* m : history.live_newest_first()) {
            if (m->body == body) return true;
        }
        return false;
    }

    void report(bool ok, const std::string& what) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", what.c_str());
        std::fflush(stdout);
        if (!ok) ++failures;
    }

    bool publish(const core::ServerConfig& server, const std::string& topic, const std::string& body) {
        const auto id = service.publish(server, {topic, body, "ntfyzero selftest", 3, {}});
        bool done = false;
        bool ok = false;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (!done && std::chrono::steady_clock::now() < deadline) {
            for (auto& e : service.drain()) {
                if (e.request_id == id && e.kind == net::NetEventKind::PublishDone) {
                    done = true;
                    ok = e.ok;
                    if (!ok) std::printf("publish error: %s\n", e.error.c_str());
                } else {
                    print_net_event(e);
                    if (e.kind == net::NetEventKind::Connection) states.push_back(e.state);
                    if (e.kind == net::NetEventKind::Event) {
                        const auto r = history.apply(e.event);
                        if (r.is_new_message()) ++new_messages;
                        if (r.kind == core::ApplyKind::Duplicate) ++duplicates;
                    }
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return ok;
    }
};

std::string random_topic() {
    std::random_device device;
    std::mt19937_64 rng(device());
    char text[17];
    std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(rng()));
    return std::string("ntfyzero-selftest-") + text;
}

int cmd_selftest(const Options& o) {
    const auto topic = random_topic();
    std::printf("server %s, throwaway topic %s\n", o.server.url.c_str(), topic.c_str());
    net::NetService service;
    Selftest t{service};
    core::ServerConfig server = o.server;
    server.auth = core::AuthType::None;

    // 1. Live delivery.
    service.set_subscriptions({{server, {topic}, ""}});
    t.report(t.wait_until([&] { return t.has_state(net::ConnectionState::Connected); }, 30),
             "stream connects (open frame received)");
    t.report(t.publish(server, topic, "one"), "publish message one");
    t.report(t.wait_until([&] { return t.has_body("one"); }, 20), "message one arrives on the stream");

    // 2. Dropped connection recovers and catches up without duplicates.
    const size_t mark = t.states.size();
    service.force_reconnect(server.url);
    t.report(t.wait_until([&] { return t.has_state(net::ConnectionState::Retrying, mark); }, 10),
             "dropped connection is detected");
    t.report(t.publish(server, topic, "two"), "publish message two while disconnected");
    t.report(t.wait_until([&] { return t.has_state(net::ConnectionState::Connected, mark); }, 30),
             "connection recovers");
    t.report(t.wait_until([&] { return t.has_body("two"); }, 20), "message two is caught up");
    std::this_thread::sleep_for(std::chrono::seconds(3));
    t.pump();
    t.report(t.new_messages == 2 && t.history.live_count() == 2,
             "exactly two messages stored (new=" + std::to_string(t.new_messages) +
                 ", duplicates seen=" + std::to_string(t.duplicates) + ")");

    // 3. Poll returns the cached messages; replaying them adds nothing.
    net::NetEvent poll_result;
    const auto poll_id = service.poll(server, topic, "all");
    const bool polled = wait_for_request(service, poll_id, poll_result, 60) && poll_result.ok;
    t.report(polled && poll_result.events.size() == 2,
             "poll since=all returns 2 messages (got " + std::to_string(poll_result.events.size()) + ")");
    int replay_new = 0;
    for (const auto& e : poll_result.events) {
        if (t.history.apply(e).is_new_message()) ++replay_new;
    }
    t.report(replay_new == 0, "full replay is de-duplicated");

    // 4. Auth check on a public topic.
    net::NetEvent auth_result;
    const auto auth_id = service.check_auth(server, topic);
    t.report(wait_for_request(service, auth_id, auth_result, 30) && auth_result.ok,
             "auth check reports the topic readable");

    // 5. Bad credentials stop with a clear error and no retry loop.
    service.stop_all();
    t.pump();
    core::ServerConfig bad = server;
    bad.auth = core::AuthType::Token;
    bad.token = "tk_ntfyzeroinvalidtoken000000";
    const size_t bad_mark = t.states.size();
    service.set_subscriptions({{bad, {topic}, ""}});
    t.report(t.wait_until([&] { return t.has_state(net::ConnectionState::AuthFailed, bad_mark); }, 30),
             "bad credentials report auth-failed");
    const size_t after_fail = t.states.size();
    std::this_thread::sleep_for(std::chrono::seconds(12));
    t.pump();
    t.report(!t.has_state(net::ConnectionState::Connecting, after_fail),
             "no reconnect attempts after auth failure (12 s window)");
    service.stop_all();

    std::printf("%s: %d failure(s)\n", t.failures ? "SELFTEST FAILED" : "SELFTEST PASSED", t.failures);
    return t.failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    if (argc < 2) {
        std::cerr << "usage: ntfyzero-cli subscribe|poll|publish|auth|selftest [options] ...\n";
        return 2;
    }
    const std::string command = argv[1];
    Options options;
    if (!parse_options(argc, argv, 2, options)) {
        return 2;
    }
    if (command == "subscribe") return cmd_subscribe(options);
    if (command == "poll") return cmd_poll(options);
    if (command == "publish") return cmd_publish(options);
    if (command == "auth") return cmd_auth(options);
    if (command == "selftest") return cmd_selftest(options);
    std::cerr << "unknown command: " << command << "\n";
    return 2;
}
