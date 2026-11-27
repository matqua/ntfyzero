// SPDX-License-Identifier: MIT

#include "message_detail_screen.h"

#include "icons.h"
#include "message_actions_screen.h"
#include "messages_screen.h"
#include "theme.h"
#include "ui_fonts.h"
#include "ui_format.h"
#include "util.h"

namespace screen {
namespace {

lv_obj_t* add_label(lv_obj_t* parent, const std::string& text, const lv_font_t* font,
                    lv_color_t color) {
    auto* label = lv_label_create(parent);
    lv_label_set_text(label, text.c_str());
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
    return label;
}

}  // namespace

MessageDetailScreen::MessageDetailScreen(viewmodel::BaseViewModel& view_model,
                                         app::AssetManager& assets)
    : BaseScreen(view_model, assets),
      topic_key_(view_model.nav().topic_key),
      message_id_(view_model.nav().message_id),
      from_inbox_(view_model.nav().text == "inbox") {
    init();
}

const core::Message* MessageDetailScreen::message() const {
    auto& repo = const_cast<MessageDetailScreen*>(this)->view_model().repo();
    const auto* h = repo.history(topic_key_);
    const auto* m = h ? h->find(message_id_) : nullptr;
    return m && !m->deleted ? m : nullptr;
}

void MessageDetailScreen::build_content(lv_obj_t* content) {
    scroll_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroll_);
    lv_obj_set_size(scroll_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_pad_hor(scroll_, 8, 0);
    lv_obj_set_style_pad_ver(scroll_, 4, 0);
    lv_obj_set_style_pad_row(scroll_, 3, 0);
    lv_obj_set_flex_flow(scroll_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(scroll_, LV_DIR_VER);

    const auto* sub = view_model().repo().find_subscription(topic_key_);
    set_title(sub ? sub->label() : "Message");

    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {"Open", [this] { open_actions(); }},
        {"File", [this] { open_attachment(); }},
        {"Delete", [this] { delete_message(); }},
        {"Next", [this] { show_next(); }},
    }});

    if (view_model().repo().mark_read(topic_key_, message_id_)) {
        view_model().notify_data_changed();
    }
}

void MessageDetailScreen::on_data_changed() {
    // Re-render only when the message itself changed or disappeared; keep the scroll position
    // when other topics receive messages.
    const auto* m = message();
    if (!m) {
        view_model().back();
        return;
    }
    if (!rendered_) {
        render();
    }
}

void MessageDetailScreen::render() {
    const auto* m = message();
    if (!m) {
        return;
    }
    rendered_ = true;
    lv_obj_clean(scroll_);
    const auto& fonts = view::ui_fonts(assets());
    const auto c = view::palette(view_model().is_dark_mode());
    const auto* sub = view_model().repo().find_subscription(topic_key_);
    const auto label = sub ? sub->label() : m->topic;

    std::string meta = view::priority_name(m->priority);
    meta += " · " + view::format_long_time(m->time);
    if (from_inbox_) {
        meta += " · " + label;
    }
    auto* meta_label = add_label(scroll_, meta, fonts.small,
                                 m->priority == 3 ? c.text_disabled
                                                  : view::priority_color(m->priority, c));
    LV_UNUSED(meta_label);

    const auto icons = view::tag_icons(m->tags);
    const auto title = view::message_title(*m, label);
    add_label(scroll_, icons.empty() ? title : icons + " " + title, fonts.bold, c.text);

    const auto body = core::display_body(*m);
    if (!body.empty()) {
        add_label(scroll_, body, fonts.normal, c.text);
    }

    const auto tags = view::tag_text(m->tags);
    if (!tags.empty()) {
        add_label(scroll_, std::string(view::icon::kTag) + " " + tags, fonts.small, c.info);
    }
    if (!m->click.empty()) {
        add_label(scroll_, std::string(view::icon::kLink) + " " + m->click, fonts.small, c.info);
    }
    for (const auto& action : m->actions) {
        std::string text = std::string(view::icon::kLightning) + " " + action.label + " (" +
                           core::action_type_name(action.type);
        if (action.type == core::ActionType::Http) {
            text += " " + action.effective_method();
        }
        text += ")";
        if (action.type == core::ActionType::Broadcast) {
            text += " - not supported";
        }
        add_label(scroll_, text, fonts.small, c.text);
    }
    if (m->attachment) {
        const auto& a = *m->attachment;
        std::string text = std::string(view::icon::kPaperclip) + " " + (a.name.empty() ? "attachment" : a.name);
        if (!a.type.empty()) {
            text += " · " + a.type;
        }
        if (a.size > 0) {
            text += " · " + core::format_size(a.size);
        }
        add_label(scroll_, text, fonts.small, c.text);
    }
    if (m->is_markdown()) {
        add_label(scroll_, "Markdown shown as plain text", fonts.small, c.text_disabled);
    }
    lv_obj_scroll_to_y(scroll_, 0, LV_ANIM_OFF);

    const bool has_targets = !m->click.empty() || !m->actions.empty();
    nav_bar().set_enabled(1, has_targets);
    nav_bar().set_enabled(2, m->attachment.has_value());
}

void MessageDetailScreen::open_actions() {
    const auto* m = message();
    if (!m || (m->click.empty() && m->actions.empty())) {
        return;
    }
    if (m->actions.empty()) {
        show_url(view_model(), m->click, "Link");
        return;
    }
    model::NavEntry entry{model::AppPage::MessageActions};
    entry.topic_key = topic_key_;
    entry.message_id = message_id_;
    view_model().navigate(entry);
}

void MessageDetailScreen::open_attachment() {
    const auto* m = message();
    if (!m || !m->attachment) {
        return;
    }
    model::NavEntry entry{model::AppPage::AttachmentView};
    entry.topic_key = topic_key_;
    entry.message_id = message_id_;
    view_model().navigate(entry);
}

void MessageDetailScreen::delete_message() {
    if (view_model().repo().delete_message(topic_key_, message_id_)) {
        view_model().toast("Message deleted");
        view_model().notify_data_changed();  // triggers back()
    }
}

void MessageDetailScreen::show_next() {
    const auto messages = list_messages(view_model().repo(), from_inbox_ ? "" : topic_key_);
    for (size_t i = 0; i < messages.size(); ++i) {
        if (messages[i].first == topic_key_ && messages[i].second->id == message_id_) {
            if (i + 1 < messages.size()) {
                view_model().show_message(messages[i + 1].first, messages[i + 1].second->id);
            } else {
                view_model().toast("No older messages");
            }
            return;
        }
    }
}

bool MessageDetailScreen::on_key(uint32_t key) {
    switch (key) {
        case LV_KEY_UP:
            lv_obj_scroll_by_bounded(scroll_, 0, 36, LV_ANIM_OFF);
            return true;
        case LV_KEY_DOWN:
            lv_obj_scroll_by_bounded(scroll_, 0, -36, LV_ANIM_OFF);
            return true;
        case LV_KEY_PREV:
            lv_obj_scroll_by_bounded(scroll_, 0, 100, LV_ANIM_OFF);
            return true;
        case LV_KEY_NEXT:
            lv_obj_scroll_by_bounded(scroll_, 0, -100, LV_ANIM_OFF);
            return true;
        case LV_KEY_RIGHT:
            show_next();
            return true;
        case LV_KEY_LEFT:
            view_model().back();
            return true;
        case LV_KEY_ENTER:
            open_actions();
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

std::vector<view::widgets::HelpRow> MessageDetailScreen::help_rows() const {
    return {
        {"F/X", "Scroll"},
        {"4 / ESC", "Back"},
        {"5 / ENTER", "Link (QR code) and actions"},
        {"6", "Attachment: details and image preview"},
        {"7", "Delete message"},
        {"8 / C", "Next (older) message"},
    };
}

}  // namespace screen
