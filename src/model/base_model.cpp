/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_model.h"

namespace model {

BaseModel::BaseModel() {
    stack_.push_back(NavEntry{});
}

bool BaseModel::dark_mode() const {
    return dark_mode_;
}

void BaseModel::set_dark_mode(bool enabled) {
    dark_mode_ = enabled;
}

void BaseModel::toggle_dark_mode() {
    dark_mode_ = !dark_mode_;
}

void BaseModel::push(NavEntry entry) {
    stack_.push_back(std::move(entry));
}

void BaseModel::replace(NavEntry entry) {
    stack_.back() = std::move(entry);
}

bool BaseModel::pop() {
    if (stack_.size() <= 1) {
        return false;
    }
    stack_.pop_back();
    return true;
}

void BaseModel::reset(NavEntry root) {
    stack_.clear();
    stack_.push_back(std::move(root));
}

void BaseModel::set_current_message(const std::string& key, const std::string& message_id) {
    stack_.back().topic_key = key;
    stack_.back().message_id = message_id;
    // The message list below selects the message shown last ("<key>\n<id>" row IDs).
    if (stack_.size() >= 2 && stack_[stack_.size() - 2].page == AppPage::Messages) {
        stack_[stack_.size() - 2].selection = key + "\n" + message_id;
    }
}

}  // namespace model
