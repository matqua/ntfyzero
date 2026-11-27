// SPDX-License-Identifier: MIT
// Modal single-field text editor on the top layer. While it is open every key goes to it, so
// digits and F/Z/X/C type text instead of acting as shortcuts.

#pragma once

#include "base_viewmodel.h"
#include "base_widget.h"

#include <functional>
#include <string>

namespace app {
class AssetManager;
}

namespace view::widgets {

struct TextEditOptions {
    std::string title;
    std::string initial;
    std::string hint;
    bool password{false};
    bool multiline{false};  // Enter inserts a newline; Tab saves
    size_t max_length{256};
};

class TextEditPopup : public BaseWidgets {
public:
    using DoneFn = std::function<void(const std::string&)>;

    TextEditPopup(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;
    void open(const TextEditOptions& options, DoneFn on_done);
    void close();
    bool visible() const;
    bool handle_key(uint32_t key);

    // The editor owned by the app shell, for screens to use.
    static TextEditPopup* instance();
    static void set_instance(TextEditPopup* popup);

private:
    void apply_theme();
    void finish(bool accept);
    static void theme_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* textarea_{nullptr};
    lv_obj_t* hint_{nullptr};
    TextEditOptions options_;
    DoneFn on_done_;
};

}  // namespace view::widgets
