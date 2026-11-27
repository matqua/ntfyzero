// SPDX-License-Identifier: MIT
// Fonts used by ntfyzero screens. Text fonts fall back to the Phosphor icon font, so a label can
// mix text and icon glyphs (see icons.h).

#pragma once

#include "lvgl.h"

namespace app {
class AssetManager;
}

namespace view {

// Sizes at the default text size; each text size step adds 1 px, with text never below 12 px.
struct UiFonts {
    const lv_font_t* small{nullptr};   // 12 px
    const lv_font_t* normal{nullptr};  // 14 px
    const lv_font_t* bold{nullptr};    // 14 px bold where available
    const lv_font_t* large{nullptr};   // 16 px bold where available
    const lv_font_t* icon{nullptr};    // Phosphor 16 px
    const lv_font_t* icon_large{nullptr};  // Phosphor 20 px
};

// The App settings "Text size" step (core::kMinTextSize..kMaxTextSize). Screens pick up a change
// when they are next built.
void set_text_size(int step);
int text_size();

// Fonts for screen content at the current text size. Loads each size once. Never returns null fonts.
const UiFonts& ui_fonts(app::AssetManager& assets);

// Fonts at the default size, for fixed-size chrome such as the bottom bar.
const UiFonts& default_ui_fonts(app::AssetManager& assets);

}  // namespace view
