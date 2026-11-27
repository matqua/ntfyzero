// SPDX-License-Identifier: MIT
// Decodes PNG and JPEG files into small previews without LVGL, so it can run off the UI thread.
// Uses libpng and libjpeg, which LVGL already links.

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace platform {

struct PreviewImage {
    int width{0};
    int height{0};
    int source_width{0};
    int source_height{0};
    std::vector<uint8_t> pixels;  // LVGL ARGB8888 byte order (B, G, R, A), rows packed
};

// Decodes path (format detected from its content) and scales it to fit max_width x max_height
// without enlarging it. Blocking.
bool decode_preview(const std::string& path,
                    int max_width,
                    int max_height,
                    PreviewImage& out,
                    std::string& error);

// Runs decode_preview on a detached worker thread. The loader may be destroyed at any time; an
// unfinished decode then completes and is discarded.
class PreviewLoader {
public:
    void start(const std::string& path, int max_width, int max_height);
    bool running() const;
    // True once, when a started decode has finished; fills image or error.
    bool take(bool& ok, PreviewImage& image, std::string& error);

private:
    struct State;
    std::shared_ptr<State> state_;
};

}  // namespace platform
