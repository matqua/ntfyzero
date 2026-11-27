// SPDX-License-Identifier: MIT
// A message's attachment: name, type, size and expiry. PNG and JPEG files within the size limit
// are downloaded and previewed; other types are listed only, with their link as a QR code.

#pragma once

#include "base_screen.h"
#include "image_decoder.h"

#include <string>

namespace screen {

class AttachmentScreen : public BaseScreen {
public:
    AttachmentScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~AttachmentScreen() override;

    bool on_key(uint32_t key) override;
    std::string help_name() const override { return "ATTACHMENT"; }
    std::vector<view::widgets::HelpRow> help_rows() const override;

private:
    enum class Stage { Idle, Waiting, Downloading, Decoding, Shown, Failed };

    void build_content(lv_obj_t* content) override;
    void on_data_changed() override;
    const core::Message* message() const;
    void begin();
    void download();
    void decode();
    void show_image(const platform::PreviewImage& image);
    void show_status(const std::string& text, bool error = false);
    void set_stage(Stage stage);
    void primary();
    void toggle_full_screen();
    void release_image();
    static void poll_cb(lv_timer_t* timer);
    void poll();

    std::string topic_key_;
    std::string message_id_;
    std::string path_;
    Stage stage_{Stage::Idle};
    bool started_{false};
    lv_obj_t* preview_{nullptr};
    lv_obj_t* status_{nullptr};
    lv_obj_t* image_{nullptr};
    lv_obj_t* full_{nullptr};
    lv_draw_buf_t* buffer_{nullptr};
    lv_timer_t* timer_{nullptr};
    platform::PreviewLoader loader_;
};

}  // namespace screen
