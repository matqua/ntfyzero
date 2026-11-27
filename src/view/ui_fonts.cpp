// SPDX-License-Identifier: MIT

#include "ui_fonts.h"

#include "asset_manager.h"
#include "types.h"

#include <algorithm>
#include <map>

namespace view {
namespace {

// Smallest text size; the device's CJK font is hard to read below this on the 320x170 screen.
constexpr int kMinPixelSize = 12;

struct FontSet {
    UiFonts fonts;
    // Built-in Montserrat fonts are const; copies let us attach an icon fallback.
    lv_font_t small_copy{};
    lv_font_t normal_copy{};
    lv_font_t bold_copy{};
    lv_font_t large_copy{};
};

std::map<int, FontSet> g_sets;  // by text size step; map nodes keep the copies' addresses stable
int g_text_size = 0;

// Desktop fallback: the largest enabled Montserrat size that is not bigger than `size`.
const lv_font_t* builtin_font(int size) {
    if (size >= 28) return &lv_font_montserrat_28;
    if (size >= 24) return &lv_font_montserrat_24;
    if (size >= 20) return &lv_font_montserrat_20;
    if (size >= 18) return &lv_font_montserrat_18;
    if (size >= 16) return &lv_font_montserrat_16;
    if (size >= 14) return &lv_font_montserrat_14;
    if (size >= 12) return &lv_font_montserrat_12;
    return &lv_font_montserrat_10;
}

const lv_font_t* with_fallback(lv_font_t* loaded, int size, lv_font_t& copy, const lv_font_t* icon) {
    if (loaded) {
        // Device: Noto CJK -> Phosphor -> Montserrat (set by AssetManager).
        if (icon && loaded->fallback != icon) {
            auto* icon_mut = const_cast<lv_font_t*>(icon);
            if (!icon_mut->fallback) {
                icon_mut->fallback = loaded->fallback;
            }
            loaded->fallback = icon;
        }
        return loaded;
    }
    copy = *builtin_font(size);
    copy.fallback = icon;
    return &copy;
}

const UiFonts& fonts_for(app::AssetManager& assets, int step) {
    step = std::clamp(step, core::kMinTextSize, core::kMaxTextSize);
    if (const auto it = g_sets.find(step); it != g_sets.end()) {
        return it->second.fonts;
    }
    auto& set = g_sets[step];
    auto& fonts = set.fonts;

    const int small = std::max(kMinPixelSize, 12 + step);
    const int normal = std::max(kMinPixelSize, 14 + step);
    const int large = std::max(kMinPixelSize, 16 + step);
    const int icon = 16 + step;
    const int icon_large = 20 + step;
    auto load_icon = [&assets](int size) {
        return static_cast<const lv_font_t*>(
            assets.load_font("Phosphor-Fill.ttf", static_cast<uint32_t>(size)));
    };
    auto load_text = [&assets](int size, app::StandardFontWeight weight) {
        return assets.load_standard_font(static_cast<uint32_t>(size), weight);
    };

    fonts.small = with_fallback(load_text(small, app::StandardFontWeight::Regular), small,
                                set.small_copy, load_icon(small));
    fonts.normal = with_fallback(load_text(normal, app::StandardFontWeight::Regular), normal,
                                 set.normal_copy, load_icon(normal));
    auto* bold = load_text(normal, app::StandardFontWeight::Bold);
    fonts.bold = bold ? with_fallback(bold, normal, set.bold_copy, load_icon(normal)) : fonts.normal;
    fonts.large = with_fallback(load_text(large, app::StandardFontWeight::Bold), large,
                                set.large_copy, load_icon(large));
    const auto* icon_font = load_icon(icon);
    const auto* icon_large_font = load_icon(icon_large);
    fonts.icon = icon_font ? icon_font : builtin_font(icon);
    fonts.icon_large = icon_large_font ? icon_large_font : builtin_font(icon_large);
    return fonts;
}

}  // namespace

void set_text_size(int step) {
    g_text_size = std::clamp(step, core::kMinTextSize, core::kMaxTextSize);
}

int text_size() {
    return g_text_size;
}

const UiFonts& ui_fonts(app::AssetManager& assets) {
    return fonts_for(assets, g_text_size);
}

const UiFonts& default_ui_fonts(app::AssetManager& assets) {
    return fonts_for(assets, 0);
}

}  // namespace view
