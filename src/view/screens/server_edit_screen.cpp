// SPDX-License-Identifier: MIT

#include "server_edit_screen.h"

#include "net_events.h"
#include "net_service.h"
#include "servers.h"
#include "text_edit_popup.h"
#include "util.h"

#include <algorithm>

namespace screen {
namespace {

constexpr const char* kUrlRow = "url";

const char* auth_label(core::AuthType type) {
    switch (type) {
        case core::AuthType::Basic: return "Username";
        case core::AuthType::Token: return "Token";
        case core::AuthType::None: break;
    }
    return "None";
}

core::AuthType cycle_auth(core::AuthType type, int delta) {
    static const core::AuthType kOrder[] = {core::AuthType::None, core::AuthType::Basic,
                                            core::AuthType::Token};
    int index = 0;
    for (int i = 0; i < 3; ++i) {
        if (kOrder[i] == type) {
            index = i;
        }
    }
    return kOrder[cycle_index(index, delta, 3)];
}

std::string masked(const std::string& secret, const char* empty_text) {
    return secret.empty() ? empty_text : std::string(std::min<size_t>(secret.size(), 10), '*');
}

viewmodel::ToastKind toast_kind(core::CheckLevel level) {
    switch (level) {
        case core::CheckLevel::Ok: return viewmodel::ToastKind::Success;
        case core::CheckLevel::Warning: return viewmodel::ToastKind::Warning;
        case core::CheckLevel::Error: break;
    }
    return viewmodel::ToastKind::Error;
}

}  // namespace

ServerEditScreen::ServerEditScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : FormScreen(view_model, assets) {
    old_url_ = view_model.nav().text;
    if (const auto* server = view_model.repo().find_server(old_url_)) {
        draft_ = *server;
    } else {
        old_url_.clear();
    }
    set_value_width(170);
    init();
}

void ServerEditScreen::build_form() {
    set_title(old_url_.empty() ? "Add server" : "Edit server");
    auto& vm = view_model();
    set_nav({{
        {"Cancel", [&vm] { vm.back(); }},
        {},
        {"Test", [this] { test(); }},
        {},
        {"Save", [this] { save(); }},
    }});
    if (old_url_.empty()) {
        select_row(kUrlRow);
    }
}

std::vector<FormRow> ServerEditScreen::rows() {
    std::vector<FormRow> rows;
    rows.push_back({kUrlRow, "Server URL",
                    draft_.url.empty() ? "(required)" : core::server_display_name(draft_.url), nullptr,
                    [this] { edit_url(); }});
    rows.push_back({"auth", "Login", auth_label(draft_.auth),
                    [this](int d) { draft_.auth = cycle_auth(draft_.auth, d); }});
    if (draft_.auth == core::AuthType::Basic) {
        rows.push_back({"user", "  Username", draft_.username.empty() ? "(required)" : draft_.username,
                        nullptr, [this] { edit_field("Username", &draft_.username, "", false); }});
        rows.push_back({"password", "  Password", masked(draft_.password, "(empty)"), nullptr,
                        [this] { edit_field("Password", &draft_.password, "", true); }});
    } else if (draft_.auth == core::AuthType::Token) {
        rows.push_back({"token", "  Access token", masked(draft_.token, "(required)"), nullptr,
                        [this] { edit_field("Access token", &draft_.token, "Starts with tk_", true); }});
    }
    rows.push_back({"tls", "Check TLS certificate", on_off(draft_.verify_tls),
                    [this](int) { draft_.verify_tls = !draft_.verify_tls; }});
    if (!draft_.verify_tls) {
        rows.push_back({"tls-note", "  Only for self-signed servers you trust", "", nullptr, nullptr,
                        true, true});
    }
    rows.push_back({"test", "Test connection", testing_ ? "Testing..." : test_result_, nullptr,
                    [this] { test(); }});
    if (!old_url_.empty()) {
        const auto topics = view_model().repo().server_topics(old_url_).size();
        if (topics > 0) {
            rows.push_back({"topics-note",
                            std::to_string(topics) + (topics == 1 ? " topic uses" : " topics use") +
                                " this server",
                            "", nullptr, nullptr, true, true});
        }
    }
    return rows;
}

void ServerEditScreen::edit_url() {
    auto* editor = view::widgets::TextEditPopup::instance();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    options.title = "Server URL";
    options.initial = draft_.url;
    options.hint = "e.g. ntfy.example.com (https:// is added)";
    editor->open(options, guarded([this](const std::string& text) {
        const auto url = core::normalize_server_url(text);
        if (url.empty()) {
            view_model().toast("Not a valid http(s) URL", viewmodel::ToastKind::Error);
            return;
        }
        draft_.url = url;
        test_result_.clear();
        changed();
    }));
}

void ServerEditScreen::edit_field(const std::string& title,
                                  std::string* field,
                                  const std::string& hint,
                                  bool password) {
    auto* editor = view::widgets::TextEditPopup::instance();
    if (!editor) {
        return;
    }
    view::widgets::TextEditOptions options;
    options.title = title;
    options.initial = *field;
    options.hint = hint;
    options.password = password;
    options.max_length = 128;
    editor->open(options, guarded([this, field](const std::string& text) {
        *field = core::trim(text);
        test_result_.clear();
        changed();
    }));
}

core::ServerConfig ServerEditScreen::cleaned() const {
    core::ServerConfig server = draft_;
    server.url = core::normalize_server_url(server.url);
    // Keep only the credentials the chosen login type uses.
    if (server.auth != core::AuthType::Basic) {
        server.username.clear();
        server.password.clear();
    }
    if (server.auth != core::AuthType::Token) {
        server.token.clear();
    }
    return server;
}

void ServerEditScreen::test() {
    if (testing_) {
        return;
    }
    const auto server = cleaned();
    if (const auto error = core::validate_server(server); !error.empty()) {
        view_model().toast(error, viewmodel::ToastKind::Error);
        return;
    }
    // Test the topics that use this server, or a probe topic when there are none.
    auto& repo = view_model().repo();
    const auto topics = repo.server_topics(old_url_.empty() ? server.url : old_url_);
    const bool probe_only = topics.empty();
    const bool has_login = server.auth != core::AuthType::None;
    testing_ = true;
    test_result_.clear();
    refresh();
    view_model().busy_toast("Testing " + core::server_display_name(server.url) + "...");
    view_model().check_auth(server, core::server_test_topics(topics),
                            guarded([this, probe_only, has_login](const net::NetEvent& result) {
                                testing_ = false;
                                const auto check = core::describe_server_check(
                                    result.ok, result.status, result.error, probe_only, has_login);
                                test_result_ = check.level == core::CheckLevel::Ok        ? "OK"
                                               : check.level == core::CheckLevel::Warning ? "Check"
                                                                                          : "Failed";
                                refresh();
                                view_model().toast(check.text, toast_kind(check.level), 5000);
                            }));
}

void ServerEditScreen::save() {
    auto& vm = view_model();
    auto& repo = vm.repo();
    const auto server = cleaned();
    if (auto error = core::validate_server(server); !error.empty()) {
        vm.toast(error, viewmodel::ToastKind::Error);
        return;
    }
    const auto previous = repo.find_server(old_url_) ? *repo.find_server(old_url_) : core::ServerConfig{};
    std::string error;
    if (!repo.save_server(server, old_url_, error)) {
        vm.toast(error, viewmodel::ToastKind::Error);
        return;
    }
    vm.sync_network();
    // Changed settings reconnect by themselves; saving unchanged ones retries a failed connection.
    if (!old_url_.empty() && net::same_connection_settings(previous, server)) {
        const auto it = vm.server_status().find(server.url);
        if (it != vm.server_status().end()) {
            const auto state = static_cast<net::ConnectionState>(it->second.state);
            if (state == net::ConnectionState::AuthFailed || state == net::ConnectionState::Retrying) {
                vm.reconnect(server.url);
            }
        }
    }
    vm.notify_data_changed();
    vm.toast(old_url_.empty() ? "Added " + core::server_display_name(server.url) : "Saved",
             viewmodel::ToastKind::Success);
    vm.back();
}

std::vector<view::widgets::HelpRow> ServerEditScreen::help_rows() const {
    return {
        {"F/X", "Select field"},
        {"ENTER", "Edit field"},
        {"Z/C", "Change login type or TLS check"},
        {"6", "Test connection (unsaved values)"},
        {"8", "Save"},
        {"4 / ESC", "Cancel"},
        {"", "Logins are stored unencrypted on the device"},
    };
}

}  // namespace screen
