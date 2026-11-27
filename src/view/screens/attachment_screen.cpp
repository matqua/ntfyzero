// SPDX-License-Identifier: MIT

#include "attachment_screen.h"

#include "attachments.h"
#include "icons.h"
#include "message_actions_screen.h"
#include "net_events.h"
#include "theme.h"
#include "ui_fonts.h"
#include "util.h"

#include "src/misc/cache/instance/lv_image_cache.h"

#include <cstring>
#include <ctime>
#include <filesystem>

namespace screen {
namespace {

constexpr uint32_t kPollMs = 100;

core::UnixTime now_seconds() {
    return static_cast<core::UnixTime>(std::time(nullptr));
}

std::string expiry_text(core::UnixTime expires, core::UnixTime now) {
    if (expires == 0) {
        return "";
    }
    const auto left = expires - now;
    if (left <= 0) {
        return "expired";
    }
    if (left < 3600) {
        return "expires in " + std::to_string((left + 59) / 60) + " min";
    }
    if (left < 2 * 86400) {
        return "expires in " + std::to_string((left + 1800) / 3600) + " h";
    }
    return "expires in " + std::to_string((left + 43200) / 86400) + " days";
}

}  // namespace

AttachmentScreen::AttachmentScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets),
      topic_key_(view_model.nav().topic_key),
      message_id_(view_model.nav().message_id),
      path_(view_model.repo().attachment_path(topic_key_, message_id_).string()) {
    init();
}

AttachmentScreen::~AttachmentScreen() {
    if (timer_) {
        lv_timer_delete(timer_);
    }
    if (full_) {
        lv_obj_delete(full_);
        full_ = nullptr;
    }
    release_image();
}

const core::Message* AttachmentScreen::message() const {
    auto& repo = const_cast<AttachmentScreen*>(this)->view_model().repo();
    const auto* h = repo.history(topic_key_);
    const auto* m = h ? h->find(message_id_) : nullptr;
    return m && !m->deleted && m->attachment ? m : nullptr;
}

void AttachmentScreen::build_content(lv_obj_t* content) {
    set_title("Attachment");
    const auto& fonts = view::ui_fonts(assets());
    const auto c = view::palette(view_model().is_dark_mode());

    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(content, 8, 0);
    lv_obj_set_style_pad_ver(content, 4, 0);
    lv_obj_set_style_pad_row(content, 2, 0);

    const auto* m = message();
    std::string name = "attachment";
    std::string details;
    std::string url;
    if (m) {
        const auto& a = *m->attachment;
        url = a.url;
        if (!a.name.empty()) {
            name = a.name;
        }
        details = a.type.empty() ? "unknown type" : a.type;
        if (a.size > 0) {
            details += " · " + core::format_size(a.size);
        }
        const auto expiry = expiry_text(a.expires, now_seconds());
        if (!expiry.empty()) {
            details += " · " + expiry;
        }
    }
    const bool image = m && core::expected_image_format(*m->attachment) != core::ImageFormat::Unknown;

    auto* title = lv_label_create(content);
    lv_label_set_text(title, (std::string(image ? view::icon::kImage : view::icon::kFile) + " " + name).c_str());
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(title, LV_PCT(100));
    lv_obj_set_style_text_font(title, fonts.bold, 0);
    lv_obj_set_style_text_color(title, c.text, 0);

    auto* meta = lv_label_create(content);
    lv_label_set_text(meta, details.c_str());
    lv_label_set_long_mode(meta, LV_LABEL_LONG_DOT);
    lv_obj_set_width(meta, LV_PCT(100));
    lv_obj_set_style_text_font(meta, fonts.small, 0);
    lv_obj_set_style_text_color(meta, c.text_disabled, 0);

    preview_ = lv_obj_create(content);
    lv_obj_remove_style_all(preview_);
    lv_obj_set_width(preview_, LV_PCT(100));
    lv_obj_set_flex_grow(preview_, 1);
    lv_obj_clear_flag(preview_, LV_OBJ_FLAG_SCROLLABLE);

    status_ = lv_label_create(preview_);
    lv_label_set_long_mode(status_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(status_, LV_PCT(100));
    lv_obj_set_style_text_align(status_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(status_, fonts.small, 0);
    lv_obj_center(status_);
    lv_label_set_text(status_, "");

    auto& vm = view_model();
    set_nav({{
        {"Back", [&vm] { vm.back(); }},
        {"Get", [this] { primary(); }, false},
        {"Link", [&vm, url, name] { show_url(vm, url, name); }, !url.empty()},
        {},
        {},
    }});
}

void AttachmentScreen::on_data_changed() {
    if (!message()) {
        view_model().back();
        return;
    }
    if (!started_) {
        started_ = true;
        begin();
    }
}

void AttachmentScreen::begin() {
    const auto* m = message();
    if (!m) {
        return;
    }
    const auto& a = *m->attachment;
    const int64_t limit = static_cast<int64_t>(view_model().repo().settings().app.attachment_max_kb) * 1024;
    switch (core::attachment_state(a, limit, now_seconds())) {
        case core::AttachmentState::NoUrl:
            show_status("This attachment has no download link.");
            return;
        case core::AttachmentState::Expired:
            show_status("The server has deleted this file.");
            return;
        case core::AttachmentState::NotImage:
            show_status("Only PNG and JPEG images can be previewed.\nPress 6 for the link as a QR code.");
            return;
        case core::AttachmentState::PreviewsOff:
            show_status("Image previews are off (Settings, App settings).\nPress 6 for the link as a QR code.");
            return;
        case core::AttachmentState::TooLarge:
            show_status("Larger than the " + core::format_size(limit) +
                        " preview limit.\nPress 6 for the link as a QR code.");
            return;
        case core::AttachmentState::Preview:
            break;
    }
    std::error_code ec;
    if (view_model().download_in_progress(path_)) {
        show_status("Downloading...");
        set_stage(Stage::Waiting);
    } else if (std::filesystem::exists(path_, ec)) {
        decode();
    } else {
        download();
    }
}

void AttachmentScreen::download() {
    const auto* m = message();
    const auto* sub = view_model().repo().find_subscription(topic_key_);
    if (!m || !sub) {
        return;
    }
    std::error_code ec;
    std::filesystem::remove(path_, ec);  // a retry replaces a file that failed to decode
    const int64_t limit = static_cast<int64_t>(view_model().repo().settings().app.attachment_max_kb) * 1024;
    show_status("Downloading...");
    set_stage(Stage::Downloading);
    view_model().download(view_model().repo().server_config(sub->server), m->attachment->url, path_,
                          limit, guarded([this](const net::NetEvent& result) {
                              if (result.ok) {
                                  decode();
                              } else {
                                  show_status("Download failed: " + result.error, true);
                                  set_stage(Stage::Failed);
                              }
                          }));
}

void AttachmentScreen::decode() {
    show_status("Loading preview...");
    set_stage(Stage::Decoding);
    loader_.start(path_, view::kScreenWidth, view::kScreenHeight);
}

void AttachmentScreen::set_stage(Stage stage) {
    stage_ = stage;
    const bool busy = stage == Stage::Waiting || stage == Stage::Downloading || stage == Stage::Decoding;
    if (busy && !timer_) {
        timer_ = lv_timer_create(poll_cb, kPollMs, this);
    } else if (!busy && timer_) {
        lv_timer_delete(timer_);
        timer_ = nullptr;
    }
    nav_bar().set_label(1, stage == Stage::Shown ? "View" : "Get");
    nav_bar().set_enabled(1, stage == Stage::Shown || stage == Stage::Failed);
}

void AttachmentScreen::poll_cb(lv_timer_t* timer) {
    if (auto* self = static_cast<AttachmentScreen*>(lv_timer_get_user_data(timer))) {
        self->poll();
    }
}

void AttachmentScreen::poll() {
    if (stage_ == Stage::Waiting) {
        // Another screen started this download; wait for it to finish.
        if (view_model().download_in_progress(path_)) {
            return;
        }
        std::error_code ec;
        if (std::filesystem::exists(path_, ec)) {
            decode();
        } else {
            show_status("Download failed", true);
            set_stage(Stage::Failed);
        }
        return;
    }
    if (stage_ != Stage::Decoding) {
        return;
    }
    bool ok = false;
    platform::PreviewImage image;
    std::string error;
    if (!loader_.take(ok, image, error)) {
        return;
    }
    if (ok) {
        show_image(image);
        set_stage(Stage::Shown);
    } else {
        show_status(error, true);
        set_stage(Stage::Failed);
    }
}

void AttachmentScreen::show_image(const platform::PreviewImage& image) {
    release_image();
    if (image.width <= 0 || image.height <= 0) {
        show_status("Empty image", true);
        return;
    }
    buffer_ = lv_draw_buf_create(static_cast<uint32_t>(image.width), static_cast<uint32_t>(image.height),
                                 LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO);
    if (!buffer_) {
        show_status("Not enough memory to show the image", true);
        return;
    }
    const size_t row_bytes = static_cast<size_t>(image.width) * 4;
    for (int y = 0; y < image.height; ++y) {
        std::memcpy(buffer_->data + static_cast<size_t>(y) * buffer_->header.stride,
                    image.pixels.data() + static_cast<size_t>(y) * row_bytes, row_bytes);
    }
    lv_label_set_text(status_, "");
    lv_obj_add_flag(status_, LV_OBJ_FLAG_HIDDEN);

    // Fit the preview area without enlarging; the full-screen view shows it at decoded size.
    lv_obj_update_layout(preview_);
    const int area_w = lv_obj_get_content_width(preview_);
    const int area_h = lv_obj_get_content_height(preview_);
    image_ = lv_image_create(preview_);
    lv_image_set_src(image_, buffer_);
    lv_obj_set_size(image_, area_w, area_h);
    lv_obj_center(image_);
    const bool fits = image.width <= area_w && image.height <= area_h;
    lv_image_set_inner_align(image_, fits ? LV_IMAGE_ALIGN_CENTER : LV_IMAGE_ALIGN_CONTAIN);
}

void AttachmentScreen::show_status(const std::string& text, bool error) {
    if (!status_) {
        return;
    }
    const auto c = view::palette(view_model().is_dark_mode());
    lv_obj_remove_flag(status_, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(status_, text.c_str());
    lv_obj_set_style_text_color(status_, error ? c.error : c.text_disabled, 0);
    lv_obj_center(status_);
}

void AttachmentScreen::release_image() {
    if (image_) {
        lv_obj_delete(image_);
        image_ = nullptr;
    }
    if (buffer_) {
        lv_image_cache_drop(buffer_);
        lv_draw_buf_destroy(buffer_);
        buffer_ = nullptr;
    }
}

void AttachmentScreen::primary() {
    if (stage_ == Stage::Shown) {
        toggle_full_screen();
    } else if (stage_ == Stage::Failed) {
        download();
    }
}

void AttachmentScreen::toggle_full_screen() {
    if (full_) {
        lv_obj_delete(full_);
        full_ = nullptr;
        return;
    }
    if (!buffer_) {
        return;
    }
    full_ = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(full_);
    lv_obj_set_size(full_, view::kScreenWidth, view::kScreenHeight);
    lv_obj_set_style_bg_color(full_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(full_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(full_, LV_OBJ_FLAG_SCROLLABLE);
    auto* img = lv_image_create(full_);
    lv_image_set_src(img, buffer_);
    lv_obj_center(img);
}

bool AttachmentScreen::on_key(uint32_t key) {
    if (full_) {
        toggle_full_screen();  // any key closes the full-screen view
        return true;
    }
    switch (key) {
        case LV_KEY_ENTER:
            primary();
            return true;
        case LV_KEY_LEFT:
            view_model().back();
            return true;
        default:
            return BaseScreen::on_key(key);
    }
}

std::vector<view::widgets::HelpRow> AttachmentScreen::help_rows() const {
    return {
        {"5 / ENTER", "Full-screen image, or retry a failed download"},
        {"6", "Download link as a QR code"},
        {"4 / ESC", "Back"},
        {"", "Images download automatically up to the size limit"},
    };
}

}  // namespace screen
