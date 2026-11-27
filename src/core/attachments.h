// SPDX-License-Identifier: MIT
// Attachment rules and image helpers. Pure C++: no LVGL, no curl, no image libraries.

#pragma once

#include "types.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace core {

enum class ImageFormat {
    Unknown,
    Png,
    Jpeg,
};

// Detects PNG or JPEG from the first bytes of a file (at least 8 bytes for PNG, 3 for JPEG).
ImageFormat sniff_image_format(std::string_view head);

// The format an attachment claims through its MIME type or, failing that, its file name.
ImageFormat expected_image_format(const Attachment& attachment);

// What the client may do with an attachment.
enum class AttachmentState {
    Preview,   // a PNG or JPEG within the size limit: download and show it
    NotImage,  // listed only
    TooLarge,  // its declared size exceeds the limit
    PreviewsOff,  // an image, but the limit is 0 (previews turned off)
    Expired,   // the server has deleted it
    NoUrl,
};

AttachmentState attachment_state(const Attachment& attachment, int64_t max_bytes, UnixTime now);

// File name for a message's downloaded attachment, stable for a topic key and message ID.
std::string attachment_file_name(const std::string& topic_key, const std::string& message_id);

struct ImageSize {
    int width{0};
    int height{0};
};

// The largest size with the same aspect ratio that fits max_width x max_height. Never enlarges;
// each side is at least 1. Returns {0, 0} for an empty input.
ImageSize fit_within(int width, int height, int max_width, int max_height);

// Area-averaging downscaler. Feed every source row in order; each row holds width pixels of
// 3 (RGB) or 4 (RGBA, straight alpha) bytes. The result is LVGL's ARGB8888 byte order
// (B, G, R, A per pixel), rows packed without padding.
class BoxScaler {
public:
    BoxScaler(int src_width, int src_height, int dst_width, int dst_height);

    void add_row(const uint8_t* row, int channels);
    int rows_added() const { return next_row_; }
    std::vector<uint8_t> finish() const;

private:
    int src_width_;
    int src_height_;
    int dst_width_;
    int dst_height_;
    int next_row_{0};
    std::vector<int> column_map_;     // source x -> destination x
    std::vector<uint64_t> sums_;      // per destination pixel: premultiplied R, G, B and alpha
    std::vector<uint32_t> counts_;    // source pixels per destination pixel
};

}  // namespace core
