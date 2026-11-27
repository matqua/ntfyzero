// SPDX-License-Identifier: MIT
// Alert popup shown over the current screen (title and first line of a new message), and the
// full-screen flash for high and urgent messages. Lives on the top layer.

#pragma once

#include "base_viewmodel.h"
#include "base_widget.h"

#include <cstdint>
#include <string>

namespace app {
class AssetManager;
}

namespace view::widgets {

struct AlertBannerContent {
    std::string title;
    std::string body;
    std::string topic_label;
    std::string tag_icons;
    int priority{3};
    int more{0};             // other messages in the same batch
    std::string topic_key;   // empty for a test alert
    std::string message_id;
};

class AlertBanner : public BaseWidgets {
public:
    AlertBanner(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);
    ~AlertBanner() override;

    void build() override;
    // duration_ms 0: shown until hide().
    void show(const AlertBannerContent& content, uint32_t duration_ms);
    void hide();
    bool visible() const;
    const AlertBannerContent& content() const { return content_; }

    // Blinks a full-screen overlay in the priority colour.
    void flash(int priority);

private:
    void apply_theme();
    void stop_flash();
    static void hide_timer_cb(lv_timer_t* timer);
    static void flash_timer_cb(lv_timer_t* timer);
    static void theme_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    AlertBannerContent content_;
    lv_obj_t* accent_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* body_{nullptr};
    lv_obj_t* footer_{nullptr};
    lv_obj_t* flash_{nullptr};
    lv_timer_t* hide_timer_{nullptr};
    lv_timer_t* flash_timer_{nullptr};
    int flash_steps_{0};
    int flash_priority_{4};
};

}  // namespace view::widgets
