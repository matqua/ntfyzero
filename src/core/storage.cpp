// SPDX-License-Identifier: MIT

#include "storage.h"

#include "json_codec.h"
#include "util.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace core {
namespace fs = std::filesystem;

namespace {

fs::path xdg_dir(const char* variable, const char* home_fallback) {
    if (const char* value = std::getenv(variable)) {
        fs::path path(value);
        if (!path.empty() && path.is_absolute()) {
            return path;
        }
    }
    if (const char* home = std::getenv("HOME")) {
        fs::path path(home);
        if (!path.empty() && path.is_absolute()) {
            return path / home_fallback;
        }
    }
    return fs::path("/tmp") / home_fallback;
}

bool make_private_dirs(const fs::path& dir, std::string& error) {
    std::error_code ec;
    if (fs::is_directory(dir, ec)) {
        return true;
    }
    fs::path current;
    for (const auto& part : dir) {
        current /= part;
        if (fs::is_directory(current, ec)) {
            continue;
        }
        if (::mkdir(current.c_str(), 0700) != 0 && errno != EEXIST) {
            error = "mkdir " + current.string() + ": " + std::strerror(errno);
            return false;
        }
    }
    return true;
}

bool write_all(int fd, std::string_view data) {
    while (!data.empty()) {
        const ssize_t written = ::write(fd, data.data(), data.size());
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        data.remove_prefix(static_cast<size_t>(written));
    }
    return true;
}

}  // namespace

StoragePaths StoragePaths::from_environment() {
    StoragePaths paths;
    paths.config_dir = xdg_dir("XDG_CONFIG_HOME", ".config") / "ntfyzero";
    paths.data_dir = xdg_dir("XDG_DATA_HOME", ".local/share") / "ntfyzero";
    return paths;
}

fs::path StoragePaths::messages_dir(const std::string& server) const {
    return data_dir / "messages" / stable_hash_hex(server);
}

fs::path StoragePaths::messages_file(const std::string& server, const std::string& topic) const {
    // Topic names are validated ([-_A-Za-z0-9]{1,64}) before they reach storage; hash anything
    // else so a bad name can never escape the directory.
    const std::string name = is_valid_topic(topic) ? topic : "x-" + stable_hash_hex(topic);
    return messages_dir(server) / (name + ".json");
}

bool read_text_file(const fs::path& path, std::string& out, std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "cannot open " + path.string();
        return false;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) {
        error = "read failed: " + path.string();
        return false;
    }
    out = buffer.str();
    return true;
}

bool atomic_write_file(const fs::path& path, std::string_view contents, std::string& error) {
    const auto dir = path.parent_path();
    if (!dir.empty() && !make_private_dirs(dir, error)) {
        return false;
    }
    const fs::path temp = path.string() + ".tmp";
    const int fd = ::open(temp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) {
        error = "open " + temp.string() + ": " + std::strerror(errno);
        return false;
    }
    // O_CREAT honours the umask; make sure an existing temp file also ends up private.
    ::fchmod(fd, 0600);
    if (!write_all(fd, contents) || ::fsync(fd) != 0) {
        error = "write " + temp.string() + ": " + std::strerror(errno);
        ::close(fd);
        ::unlink(temp.c_str());
        return false;
    }
    if (::close(fd) != 0) {
        error = "close " + temp.string() + ": " + std::strerror(errno);
        ::unlink(temp.c_str());
        return false;
    }
    if (::rename(temp.c_str(), path.c_str()) != 0) {
        error = "rename " + path.string() + ": " + std::strerror(errno);
        ::unlink(temp.c_str());
        return false;
    }
    if (!dir.empty()) {
        const int dir_fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (dir_fd >= 0) {
            ::fsync(dir_fd);
            ::close(dir_fd);
        }
    }
    return true;
}

LoadStatus Storage::load_text(const fs::path& path, std::string& text, std::string& error) const {
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        return LoadStatus::Missing;
    }
    if (!read_text_file(path, text, error)) {
        return LoadStatus::Invalid;
    }
    return LoadStatus::Loaded;
}

LoadStatus Storage::load_settings(Settings& settings, std::string& error) const {
    std::string text;
    const auto status = load_text(paths_.settings_file(), text, error);
    if (status != LoadStatus::Loaded) {
        return status;
    }
    Settings loaded;
    if (!decode_settings(text, loaded, error)) {
        return LoadStatus::Invalid;
    }
    settings = loaded;
    return LoadStatus::Loaded;
}

bool Storage::save_settings(const Settings& settings, std::string& error) const {
    return atomic_write_file(paths_.settings_file(), encode_settings(settings), error);
}

LoadStatus Storage::load_servers(std::vector<ServerConfig>& servers, std::string& error) const {
    std::string text;
    const auto status = load_text(paths_.servers_file(), text, error);
    if (status != LoadStatus::Loaded) {
        return status;
    }
    std::vector<ServerConfig> loaded;
    if (!decode_servers(text, loaded, error)) {
        return LoadStatus::Invalid;
    }
    servers = std::move(loaded);
    return LoadStatus::Loaded;
}

bool Storage::save_servers(const std::vector<ServerConfig>& servers, std::string& error) const {
    return atomic_write_file(paths_.servers_file(), encode_servers(servers), error);
}

LoadStatus Storage::load_subscriptions(std::vector<Subscription>& subscriptions,
                                       std::string& error) const {
    std::string text;
    const auto status = load_text(paths_.subscriptions_file(), text, error);
    if (status != LoadStatus::Loaded) {
        return status;
    }
    std::vector<Subscription> loaded;
    if (!decode_subscriptions(text, loaded, error)) {
        return LoadStatus::Invalid;
    }
    subscriptions = std::move(loaded);
    return LoadStatus::Loaded;
}

bool Storage::save_subscriptions(const std::vector<Subscription>& subscriptions,
                                 std::string& error) const {
    return atomic_write_file(paths_.subscriptions_file(), encode_subscriptions(subscriptions), error);
}

LoadStatus Storage::load_history(const std::string& server,
                                 const std::string& topic,
                                 TopicHistory& history,
                                 std::string& error) const {
    std::string text;
    const auto status = load_text(paths_.messages_file(server, topic), text, error);
    if (status != LoadStatus::Loaded) {
        return status;
    }
    std::vector<Message> messages;
    std::deque<std::string> control_ids;
    if (!decode_messages(text, messages, control_ids, error)) {
        return LoadStatus::Invalid;
    }
    history.set_messages(std::move(messages));
    history.set_control_ids(std::move(control_ids));
    return LoadStatus::Loaded;
}

bool Storage::save_history(const std::string& server,
                           const std::string& topic,
                           const TopicHistory& history,
                           std::string& error) const {
    return atomic_write_file(paths_.messages_file(server, topic),
                             encode_messages(history.messages(), history.control_ids()),
                             error);
}

void Storage::remove_history(const std::string& server, const std::string& topic) const {
    std::error_code ec;
    fs::remove(paths_.messages_file(server, topic), ec);
}

}  // namespace core
