/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "app.h"

#include "alert_banner.h"
#include "alert_service.h"
#include "application_config.h"
#include "asset_manager.h"
#include "help_popup.h"
#include "logger.h"
#include "linux_input.h"
#include "screenshot_service.h"
#include "screen_manager.h"
#include "base_viewmodel.h"
#include "theme.h"
#include "text_edit_popup.h"
#include "toast.h"
#include "ui_fonts.h"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>

#if USE_DESKTOP
#include "desktop_simulator_frame.h"
#endif

#if !USE_DESKTOP
#if APP_USE_DRM
#include "src/drivers/display/drm/lv_linux_drm.h"
#else
#include "src/drivers/display/fb/lv_linux_fbdev.h"
#endif
#endif

#ifndef APP_FRAMEBUFFER_DEVICE
#define APP_FRAMEBUFFER_DEVICE "/dev/fb0"
#endif

#ifndef APP_DRM_DEVICE
#define APP_DRM_DEVICE "/dev/dri/card0"
#endif

#ifndef APP_DRM_CONNECTOR_ID
#define APP_DRM_CONNECTOR_ID -1
#endif

#ifndef APP_CONFIG_FILE
#define APP_CONFIG_FILE "ntfyzero.conf"
#endif

namespace app {
namespace {

using view::widgets::ToastTone;

// Upper bound on one main-loop sleep, so work queued outside LVGL timers waits at most this long.
constexpr uint32_t kMaxIdleSleepMs = 50;

// Set by SIGTERM/SIGINT/SIGHUP. The launcher signals the app's process group when the user goes
// HOME; ending the main loop lets the normal shutdown save state. On the desktop SDL turns these
// signals into a quit event instead.
volatile std::sig_atomic_t stop_signal = 0;

void on_stop_signal(int signal_number) {
    stop_signal = signal_number;
}

void install_stop_signal_handlers() {
#if !USE_DESKTOP
    struct sigaction action {};
    action.sa_handler = on_stop_signal;
    sigemptyset(&action.sa_mask);
    for (int signal_number : {SIGTERM, SIGINT, SIGHUP}) {
        sigaction(signal_number, &action, nullptr);
    }
#endif
}

void quit_requested_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* running = static_cast<bool*>(lv_observer_get_user_data(observer));
    if (running && lv_subject_get_int(subject)) {
        *running = false;
    }
}

ToastTone to_tone(viewmodel::ToastKind kind) {
    switch (kind) {
        case viewmodel::ToastKind::Success:
            return ToastTone::Success;
        case viewmodel::ToastKind::Warning:
            return ToastTone::Warning;
        case viewmodel::ToastKind::Error:
            return ToastTone::Error;
        default:
            return ToastTone::Default;
    }
}

// Bare F/Z/X/C act as arrows when no text field is open (store key convention).
uint32_t translate_arrow_letter(uint32_t key) {
    switch (key) {
        case 'f':
        case 'F':
            return LV_KEY_UP;
        case 'x':
        case 'X':
            return LV_KEY_DOWN;
        case 'z':
        case 'Z':
            return LV_KEY_LEFT;
        case 'c':
        case 'C':
            return LV_KEY_RIGHT;
        default:
            return key;
    }
}

// Owns the top-layer popups and routes every key:
// screenshot -> help -> help popup -> text editor -> ESC/exit -> current screen -> nav buttons.
class ShortcutController {
public:
    ShortcutController(viewmodel::BaseViewModel& view_model,
                       AssetManager& assets,
                       ScreenManager& screen_manager)
        : view_model_(view_model),
          screen_manager_(screen_manager),
          banner_(std::make_unique<view::widgets::AlertBanner>(lv_layer_top(), view_model, assets)),
          alerts_(std::make_unique<AlertService>(view_model, assets, *banner_)),
          toast_(std::make_unique<view::widgets::Toast>(lv_layer_top(), view_model, assets)),
          help_popup_(std::make_unique<view::widgets::HelpPopup>(lv_layer_top(), view_model, assets)),
          editor_(std::make_unique<view::widgets::TextEditPopup>(lv_layer_top(), view_model, assets)) {
        banner_->build();  // first, so the toast and popups draw above it
        toast_->build();
        help_popup_->build();
        editor_->build();
        view::widgets::TextEditPopup::set_instance(editor_.get());
        view_model_.set_alert_sink(alerts_.get());
        toast_observer_ = lv_subject_add_observer(view_model_.toast_subject(), toast_observer_cb, this);
        toast_timer_ = lv_timer_create(toast_timer_cb, 250, this);
        platform::set_global_key_listener(global_key_listener, this);
        platform::set_key_release_listener(key_release_listener, this);
    }

    ~ShortcutController() {
        platform::clear_key_release_listener(key_release_listener, this);
        platform::clear_global_key_listener(global_key_listener, this);
        if (toast_timer_) {
            lv_timer_delete(toast_timer_);
        }
        if (toast_observer_) {
            lv_observer_remove(toast_observer_);
        }
        view::widgets::TextEditPopup::set_instance(nullptr);
        view_model_.set_alert_sink(nullptr);
    }

    ShortcutController(const ShortcutController&) = delete;
    ShortcutController& operator=(const ShortcutController&) = delete;

private:
    // Shows the next queued toast once the current one has gone.
    // A busy toast ("Sending...") gives way to the next one at once.
    void pump_toasts() {
        if (toast_->visible() && !showing_busy_toast_) {
            return;
        }
        if (auto request = view_model_.take_toast()) {
            toast_->show(request->text, to_tone(request->kind), request->duration_ms);
            showing_busy_toast_ = request->busy;
        }
    }

    void take_screenshot() {
        const auto result = platform::screenshot::capture_active_screen();
        if (result.success) {
            LOG_INFO("screenshot saved: {}", result.path);
            showing_busy_toast_ = false;
            toast_->show_highlighted("Saved to ", result.path, "", ToastTone::Success, 5200, true);
        } else {
            LOG_WARN("screenshot failed: {}", result.error);
            showing_busy_toast_ = false;
            toast_->show("Screenshot failed: " + result.error, ToastTone::Error, 3200);
        }
    }

    bool handle_key(uint32_t key, bool long_pressed) {
        if (long_pressed) {
            if (key == LV_KEY_ESC && exit_armed_ && exit_key_pressed_ == key) {
                toast_->hide();
                view_model_.request_quit();
            }
            return true;
        }

        if (key == platform::kKeyPrintScreen) {
            take_screenshot();
            return true;
        }

        // The key that silences a repeating alert does nothing else.
        if (alerts_->acknowledge()) {
            return true;
        }

        if (banner_->visible() && !help_popup_->visible() && !editor_->visible()) {
            if (key == LV_KEY_ESC) {
                banner_->hide();
                return true;
            }
            if (key == LV_KEY_ENTER && !banner_->content().topic_key.empty()) {
                const auto content = banner_->content();
                banner_->hide();
                model::NavEntry entry{model::AppPage::MessageDetail};
                entry.topic_key = content.topic_key;
                entry.message_id = content.message_id;
                view_model_.navigate(entry);
                return true;
            }
        }

        if (key == platform::kKeyHelp) {
            if (editor_->visible()) {
                return true;
            }
            toast_->hide();
            if (help_popup_->visible()) {
                help_popup_->hide();
            } else if (auto* screen = screen_manager_.current()) {
                help_popup_->show(screen->help_name(), screen->help_rows());
            }
            return true;
        }

        if (help_popup_->visible()) {
            return help_popup_->handle_key(translate_arrow_letter(key));
        }

        if (editor_->visible()) {
            editor_->handle_key(key);
            return true;  // digits type text; they must not fire nav buttons
        }

        if (key == LV_KEY_ESC && view_model_.nav_depth() <= 1) {
            exit_key_pressed_ = key;
            exit_armed_ = true;
            showing_busy_toast_ = false;
            toast_->show_persistent_highlighted("Hold ", "ESC", " to exit", ToastTone::Warning);
            return true;
        }

        // Unconsumed 4-8 fall through to the nav bar buttons.
        return screen_manager_.dispatch_key(translate_arrow_letter(key));
    }

    void handle_release(uint32_t key) {
        if (key != exit_key_pressed_) {
            return;
        }
        if (exit_armed_) {
            toast_->hide();
        }
        exit_key_pressed_ = 0;
        exit_armed_ = false;
    }

    static bool global_key_listener(uint32_t key, const char*, bool long_pressed, void* user_data) {
        auto* controller = static_cast<ShortcutController*>(user_data);
        return controller && controller->handle_key(key, long_pressed);
    }

    static void key_release_listener(uint32_t key, const char*, void* user_data) {
        if (auto* controller = static_cast<ShortcutController*>(user_data)) {
            controller->handle_release(key);
        }
    }

    static void toast_observer_cb(lv_observer_t* observer, lv_subject_t*) {
        if (auto* controller = static_cast<ShortcutController*>(lv_observer_get_user_data(observer))) {
            controller->pump_toasts();
        }
    }

    static void toast_timer_cb(lv_timer_t* timer) {
        if (auto* controller = static_cast<ShortcutController*>(lv_timer_get_user_data(timer))) {
            controller->pump_toasts();
        }
    }

    viewmodel::BaseViewModel& view_model_;
    ScreenManager& screen_manager_;
    std::unique_ptr<view::widgets::AlertBanner> banner_;
    std::unique_ptr<AlertService> alerts_;
    std::unique_ptr<view::widgets::Toast> toast_;
    std::unique_ptr<view::widgets::HelpPopup> help_popup_;
    std::unique_ptr<view::widgets::TextEditPopup> editor_;
    lv_observer_t* toast_observer_{nullptr};
    lv_timer_t* toast_timer_{nullptr};
    bool showing_busy_toast_{false};
    uint32_t exit_key_pressed_{0};
    bool exit_armed_{false};
};

#if !USE_DESKTOP
lv_display_t* init_device_display() {
#if APP_USE_DRM
    auto* display = lv_linux_drm_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_drm_set_file(display, APP_DRM_DEVICE, APP_DRM_CONNECTOR_ID) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#else
    auto* display = lv_linux_fbdev_create();
    if (!display) {
        return nullptr;
    }

    if (lv_linux_fbdev_set_file(display, APP_FRAMEBUFFER_DEVICE) != LV_RESULT_OK) {
        lv_display_delete(display);
        return nullptr;
    }

    platform::init_key_input(display);
    return display;
#endif
}
#endif

} // namespace

int Application::run() {
    logger::Logger::init();
    logger::Logger::set_tag("ntfyzero");

    lv_init();

    AssetManager assets;
    for (const auto& root : assets.roots()) {
        LOG_INFO("asset root: {}", root.string());
    }

    viewmodel::BaseViewModel view_model;

#if USE_DESKTOP
    DesktopSimulatorFrame simulator_frame(assets);
    auto* display = simulator_frame.display();
    // Widgets must never join an LVGL focus group: every key is routed by ShortcutController,
    // and a focused textarea would receive it a second time.
    lv_group_set_default(nullptr);
#else
    auto* display = init_device_display();
#endif
    if (!display) {
        LOG_ERROR("failed to initialize display");
        return 1;
    }

    for (const auto& warning : view_model.start()) {
        LOG_WARN("{}", warning);
        view_model.toast(warning, viewmodel::ToastKind::Warning, 4000);
    }

    view::set_text_size(view_model.repo().settings().app.text_size);

    // settings.json is the theme source. The packaged ini only seeds it on first run.
    if (!view_model.repo().settings_found()) {
        ApplicationConfig config;
        std::string config_error;
        if (load_application_config(APP_CONFIG_FILE, config, config_error)) {
            view_model.set_dark_mode(config.dark_mode);
            LOG_INFO("seeded theme from {} (dark_mode={})", APP_CONFIG_FILE,
                     config.dark_mode ? "yes" : "no");
        } else {
            LOG_WARN("no settings.json and {} unreadable: {}", APP_CONFIG_FILE, config_error);
        }
    }

    auto* standard_font = assets.load_standard_font(14);
    view::apply_lvgl_theme(display,
                           view_model.is_dark_mode(),
                           standard_font ? standard_font : LV_FONT_DEFAULT);

#if USE_DESKTOP
    simulator_frame.bind_dark_mode(view_model.dark_mode_subject());
#endif

    {
        ScreenManager screen_manager(view_model, assets);
        ShortcutController shortcuts(view_model, assets, screen_manager);
        screen_manager.start();

        bool running = true;
        auto* quit_observer = lv_subject_add_observer(view_model.quit_requested_subject(),
                                                      quit_requested_observer,
                                                      &running);

        LOG_INFO("LVGL app started at {}x{}", lv_display_get_horizontal_resolution(display),
                 lv_display_get_vertical_resolution(display));
        install_stop_signal_handlers();
        while (running && stop_signal == 0
#if USE_DESKTOP
               && simulator_frame.process_events()
#endif
        ) {
            // Sleep until the next LVGL timer (input polling included) is due. Use an OS sleep:
            // on the device no delay callback is set, so lv_delay_ms() busy-waits and kept a
            // core at 100%.
            const uint32_t next_timer_ms = lv_timer_handler();
            std::this_thread::sleep_for(
                std::chrono::milliseconds(std::clamp<uint32_t>(next_timer_ms, 1, kMaxIdleSleepMs)));
        }

        if (stop_signal != 0) {
            LOG_INFO("stopping on signal {}", static_cast<int>(stop_signal));
        }
        if (quit_observer) {
            lv_observer_remove(quit_observer);
        }
    }

    view_model.shutdown();
    LOG_INFO("shutdown complete");
    return 0;
}

} // namespace app
