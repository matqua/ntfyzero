// SPDX-License-Identifier: MIT
// QR code in a white box, drawn at the largest whole number of pixels per module that fits.

#pragma once

#include "lvgl.h"

#include <string>

namespace view::widgets {

// Modules per side of the QR code LVGL builds for text (byte mode, medium error correction),
// or 0 when the text does not fit any QR version.
int qr_modules(const std::string& text);

// Pixels per module for text within max_px, or 0 when it does not fit.
int qr_scale(const std::string& text, int max_px);

// Creates the white box with the code inside. max_px limits the code itself; border is the white
// margin around it. Returns null when the code does not fit at one pixel per module.
lv_obj_t* create_qr(lv_obj_t* parent, const std::string& text, int max_px, int border);

}  // namespace view::widgets
