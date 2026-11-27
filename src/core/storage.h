// SPDX-License-Identifier: MIT
// JSON file storage under the XDG config and data directories.
// Files are written atomically (temp file, fsync, rename) with mode 0600.

#pragma once

#include "topic_history.h"
#include "types.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace core {

struct StoragePaths {
    std::filesystem::path config_dir;  // .../ntfyzero
    std::filesystem::path data_dir;    // .../ntfyzero

    // $XDG_CONFIG_HOME/ntfyzero (default ~/.config/ntfyzero) and
    // $XDG_DATA_HOME/ntfyzero (default ~/.local/share/ntfyzero).
    static StoragePaths from_environment();

    std::filesystem::path settings_file() const { return config_dir / "settings.json"; }
    std::filesystem::path servers_file() const { return config_dir / "servers.json"; }
    std::filesystem::path subscriptions_file() const { return config_dir / "subscriptions.json"; }
    std::filesystem::path messages_dir(const std::string& server) const;
    std::filesystem::path messages_file(const std::string& server, const std::string& topic) const;
    std::filesystem::path attachments_dir() const { return data_dir / "attachments"; }
};

bool read_text_file(const std::filesystem::path& path, std::string& out, std::string& error);

// Creates parent directories (mode 0700), writes path.tmp with mode 0600, fsyncs, renames over
// path and fsyncs the directory.
bool atomic_write_file(const std::filesystem::path& path,
                       std::string_view contents,
                       std::string& error);

// Result of loading a file that may legitimately not exist yet.
enum class LoadStatus {
    Loaded,
    Missing,  // defaults used
    Invalid,  // unreadable or unparsable; defaults used; error describes why
};

class Storage {
public:
    explicit Storage(StoragePaths paths) : paths_(std::move(paths)) {}

    const StoragePaths& paths() const { return paths_; }

    LoadStatus load_settings(Settings& settings, std::string& error) const;
    bool save_settings(const Settings& settings, std::string& error) const;

    LoadStatus load_servers(std::vector<ServerConfig>& servers, std::string& error) const;
    bool save_servers(const std::vector<ServerConfig>& servers, std::string& error) const;

    LoadStatus load_subscriptions(std::vector<Subscription>& subscriptions,
                                  std::string& error) const;
    bool save_subscriptions(const std::vector<Subscription>& subscriptions,
                            std::string& error) const;

    LoadStatus load_history(const std::string& server,
                            const std::string& topic,
                            TopicHistory& history,
                            std::string& error) const;
    bool save_history(const std::string& server,
                      const std::string& topic,
                      const TopicHistory& history,
                      std::string& error) const;
    void remove_history(const std::string& server, const std::string& topic) const;

private:
    LoadStatus load_text(const std::filesystem::path& path,
                         std::string& text,
                         std::string& error) const;

    StoragePaths paths_;
};

}  // namespace core
