// SPDX-License-Identifier: MIT

#include "net_service.h"

#include "http.h"
#include "json_codec.h"
#include "util.h"

#include "nlohmann/json.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

namespace net {

bool same_connection_settings(const core::ServerConfig& a, const core::ServerConfig& b) {
    return a.url == b.url && a.auth == b.auth && a.username == b.username &&
           a.password == b.password && a.token == b.token && a.verify_tls == b.verify_tls;
}

NetService::NetService(size_t worker_count) {
    global_init();
    for (size_t i = 0; i < worker_count; ++i) {
        workers_.emplace_back([this] { worker_loop(); });
    }
}

NetService::~NetService() {
    stop_all();
    {
        std::lock_guard<std::mutex> lock(jobs_mutex_);
        stopping_ = true;
        jobs_.clear();
    }
    jobs_cv_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void NetService::set_subscriptions(const std::vector<ServerSubscription>& subscriptions) {
    std::set<std::string> wanted;
    for (const auto& sub : subscriptions) {
        if (sub.topics.empty()) {
            continue;
        }
        wanted.insert(sub.server.url);
        auto it = subscribers_.find(sub.server.url);
        if (it != subscribers_.end()) {
            const auto& current = *it->second;
            if (current.topics() == sub.topics &&
                same_connection_settings(current.server(), sub.server)) {
                continue;
            }
            it->second->stop();
            subscribers_.erase(it);
        }
        auto subscriber =
            std::make_unique<ServerSubscriber>(sub.server, sub.topics, sub.since, queue_);
        subscriber->start();
        subscribers_[sub.server.url] = std::move(subscriber);
    }
    for (auto it = subscribers_.begin(); it != subscribers_.end();) {
        if (wanted.count(it->first) == 0) {
            it->second->stop();
            it = subscribers_.erase(it);
        } else {
            ++it;
        }
    }
}

void NetService::force_reconnect(const std::string& server) {
    const auto it = subscribers_.find(server);
    if (it != subscribers_.end()) {
        it->second->force_reconnect();
    }
}

void NetService::reconnect_now(const std::string& server) {
    const auto it = subscribers_.find(server);
    if (it != subscribers_.end()) {
        it->second->reconnect_now();
    }
}

void NetService::stop_all() {
    for (auto& [url, subscriber] : subscribers_) {
        subscriber->stop();
    }
    subscribers_.clear();
}

uint64_t NetService::submit(std::function<void(uint64_t)> job) {
    const uint64_t id = next_id_++;
    {
        std::lock_guard<std::mutex> lock(jobs_mutex_);
        jobs_.emplace_back(id, std::move(job));
    }
    jobs_cv_.notify_one();
    return id;
}

void NetService::worker_loop() {
    while (true) {
        std::pair<uint64_t, std::function<void(uint64_t)>> job;
        {
            std::unique_lock<std::mutex> lock(jobs_mutex_);
            jobs_cv_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
            if (stopping_) {
                return;
            }
            job = std::move(jobs_.front());
            jobs_.pop_front();
        }
        job.second(job.first);
    }
}

uint64_t NetService::poll(const core::ServerConfig& server,
                          const std::string& topic,
                          const std::string& since) {
    return submit([this, server, topic, since](uint64_t id) {
        auto request = make_request(server, "GET", subscribe_url(server.url, {topic}, since, true));
        request.timeout_seconds = 60;
        request.max_body_bytes = 16 * 1024 * 1024;
        const auto response = perform(request);
        NetEvent event;
        event.kind = NetEventKind::PollDone;
        event.request_id = id;
        event.server = server.url;
        event.topic = topic;
        event.status = response.status;
        event.ok = response.ok();
        event.truncated = response.header("x-messages-truncated") == "1";
        if (event.ok) {
            core::LineSplitter splitter(1024 * 1024);
            const auto on_line = [&](std::string_view line) {
                auto parsed = core::parse_event(line);
                if (parsed.ok && core::is_persisted_event(parsed.event.event)) {
                    event.events.push_back(std::move(parsed.event));
                }
            };
            splitter.feed(response.body, on_line);
            splitter.feed("\n", on_line);  // flush a final line without a newline
        } else {
            event.error = describe_failure(response);
        }
        queue_.push(std::move(event));
    });
}

uint64_t NetService::publish(const core::ServerConfig& server, const PublishRequest& publish) {
    return submit([this, server, publish](uint64_t id) {
        auto request = make_request(server, "POST", server.url + "/" + publish.topic);
        request.body = publish.message;
        if (!publish.title.empty()) {
            request.headers.emplace_back("X-Title", publish.title);
        }
        if (publish.priority != 3) {
            request.headers.emplace_back("X-Priority", std::to_string(publish.priority));
        }
        if (!publish.tags.empty()) {
            std::string tags;
            for (const auto& tag : publish.tags) {
                tags += (tags.empty() ? "" : ",") + tag;
            }
            request.headers.emplace_back("X-Tags", tags);
        }
        const auto response = perform(request);
        NetEvent event;
        event.kind = NetEventKind::PublishDone;
        event.request_id = id;
        event.server = server.url;
        event.topic = publish.topic;
        event.status = response.status;
        event.ok = response.ok();
        if (event.ok) {
            auto parsed = core::parse_event(response.body);
            if (parsed.ok) {
                event.event = std::move(parsed.event);
            }
        } else {
            event.error = describe_failure(response);
        }
        queue_.push(std::move(event));
    });
}

uint64_t NetService::check_auth(const core::ServerConfig& server, const std::string& topic) {
    return submit([this, server, topic](uint64_t id) {
        auto request = make_request(server, "GET", server.url + "/" + topic + "/auth");
        request.timeout_seconds = 15;
        const auto response = perform(request);
        NetEvent event;
        event.kind = NetEventKind::AuthChecked;
        event.request_id = id;
        event.server = server.url;
        event.topic = topic;
        event.status = response.status;
        if (response.ok()) {
            const auto json = nlohmann::json::parse(response.body, nullptr, false);
            event.ok = json.is_object() && json.value("success", false);
            if (!event.ok) {
                event.error = "unexpected response (not an ntfy server?)";
            }
        } else if (response.status == 404 && ntfy_error_code(response) / 100 == 404) {
            // An ntfy server older than the /auth endpoint: reachable is good enough. A 404 without
            // ntfy's JSON error body is not an ntfy server.
            event.ok = true;
        } else {
            event.error = describe_failure(response);
        }
        queue_.push(std::move(event));
    });
}

uint64_t NetService::run_http_action(const core::Action& action) {
    return submit([this, action](uint64_t id) {
        HttpRequest request;
        request.method = action.effective_method();
        request.url = action.url;
        request.timeout_seconds = 20;
        request.max_body_bytes = 64 * 1024;
        if (request.method != "GET" && request.method != "HEAD") {
            request.body = action.body;
        }
        for (const auto& [name, value] : action.headers) {
            request.headers.emplace_back(name, value);
        }
        NetEvent event;
        event.kind = NetEventKind::ActionDone;
        event.request_id = id;
        if (action.url.rfind("http://", 0) != 0 && action.url.rfind("https://", 0) != 0) {
            event.error = "action URL must be http or https";
        } else {
            const auto response = perform(request);
            event.status = response.status;
            event.ok = response.ok();
            if (!event.ok) {
                event.error = describe_failure(response);
            }
        }
        queue_.push(std::move(event));
    });
}

uint64_t NetService::download(const core::ServerConfig& server,
                              const std::string& url,
                              const std::string& path,
                              int64_t max_bytes) {
    return submit([this, server, url, path, max_bytes](uint64_t id) {
        HttpRequest request;
        request.url = url;
        request.timeout_seconds = 120;
        request.max_body_bytes = max_bytes;
        if (url.rfind(server.url + "/", 0) == 0) {
            request.authorization = core::authorization_header(server);
            request.verify_tls = server.verify_tls;
        }
        NetEvent event;
        event.kind = NetEventKind::DownloadDone;
        event.request_id = id;
        event.server = server.url;
        event.path = path;

        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        const std::string part = path + ".part";
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out) {
            event.error = "cannot write " + part;
            queue_.push(std::move(event));
            return;
        }
        request.on_data = [&out](const char* data, size_t size) {
            out.write(data, static_cast<std::streamsize>(size));
        };
        const auto response = perform(request);
        out.close();
        event.status = response.status;
        event.ok = response.ok() && out.good();
        if (event.ok) {
            std::filesystem::rename(part, path, ec);
            if (ec) {
                event.ok = false;
                event.error = ec.message();
            }
        } else {
            event.error = response.too_large ? "larger than the attachment size limit"
                                             : describe_failure(response);
        }
        if (!event.ok) {
            std::filesystem::remove(part, ec);
        }
        queue_.push(std::move(event));
    });
}

}  // namespace net
