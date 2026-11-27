// SPDX-License-Identifier: MIT

#include "attachments.h"

#include "util.h"

#include <algorithm>

namespace core {
namespace {

bool ends_with(const std::string& text, std::string_view suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}  // namespace

ImageFormat sniff_image_format(std::string_view head) {
    static constexpr unsigned char kPng[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    if (head.size() >= sizeof(kPng) &&
        std::equal(std::begin(kPng), std::end(kPng),
                   reinterpret_cast<const unsigned char*>(head.data()))) {
        return ImageFormat::Png;
    }
    if (head.size() >= 3 && static_cast<unsigned char>(head[0]) == 0xff &&
        static_cast<unsigned char>(head[1]) == 0xd8 && static_cast<unsigned char>(head[2]) == 0xff) {
        return ImageFormat::Jpeg;
    }
    return ImageFormat::Unknown;
}

ImageFormat expected_image_format(const Attachment& attachment) {
    std::string type = to_lower(trim(attachment.type));
    if (const auto semicolon = type.find(';'); semicolon != std::string::npos) {
        type = trim(type.substr(0, semicolon));
    }
    if (type == "image/png") {
        return ImageFormat::Png;
    }
    if (type == "image/jpeg" || type == "image/jpg" || type == "image/pjpeg") {
        return ImageFormat::Jpeg;
    }
    if (!type.empty() && type != "application/octet-stream") {
        return ImageFormat::Unknown;
    }
    const auto name = to_lower(trim(attachment.name));
    if (ends_with(name, ".png")) {
        return ImageFormat::Png;
    }
    if (ends_with(name, ".jpg") || ends_with(name, ".jpeg")) {
        return ImageFormat::Jpeg;
    }
    return ImageFormat::Unknown;
}

AttachmentState attachment_state(const Attachment& attachment, int64_t max_bytes, UnixTime now) {
    if (attachment.url.empty()) {
        return AttachmentState::NoUrl;
    }
    if (attachment.expires != 0 && now >= attachment.expires) {
        return AttachmentState::Expired;
    }
    if (expected_image_format(attachment) == ImageFormat::Unknown) {
        return AttachmentState::NotImage;
    }
    if (max_bytes <= 0) {
        return AttachmentState::PreviewsOff;
    }
    if (attachment.size > max_bytes) {
        return AttachmentState::TooLarge;
    }
    return AttachmentState::Preview;
}

std::string attachment_file_name(const std::string& topic_key, const std::string& message_id) {
    return stable_hash_hex(topic_key + "\n" + message_id);
}

ImageSize fit_within(int width, int height, int max_width, int max_height) {
    if (width <= 0 || height <= 0 || max_width <= 0 || max_height <= 0) {
        return {0, 0};
    }
    if (width <= max_width && height <= max_height) {
        return {width, height};
    }
    // Compare max_width / width with max_height / height without floating point.
    const bool width_limited = static_cast<int64_t>(max_width) * height <=
                               static_cast<int64_t>(max_height) * width;
    ImageSize size;
    if (width_limited) {
        size.width = max_width;
        size.height = static_cast<int>((static_cast<int64_t>(height) * max_width + width / 2) / width);
    } else {
        size.height = max_height;
        size.width = static_cast<int>((static_cast<int64_t>(width) * max_height + height / 2) / height);
    }
    size.width = std::clamp(size.width, 1, max_width);
    size.height = std::clamp(size.height, 1, max_height);
    return size;
}

BoxScaler::BoxScaler(int src_width, int src_height, int dst_width, int dst_height)
    : src_width_(std::max(src_width, 0)),
      src_height_(std::max(src_height, 0)),
      dst_width_(std::max(dst_width, 0)),
      dst_height_(std::max(dst_height, 0)),
      column_map_(static_cast<size_t>(src_width_)),
      sums_(static_cast<size_t>(dst_width_) * dst_height_ * 4, 0),
      counts_(static_cast<size_t>(dst_width_) * dst_height_, 0) {
    for (int x = 0; x < src_width_; ++x) {
        column_map_[static_cast<size_t>(x)] =
            dst_width_ ? static_cast<int>(static_cast<int64_t>(x) * dst_width_ / src_width_) : 0;
    }
}

void BoxScaler::add_row(const uint8_t* row, int channels) {
    if (next_row_ >= src_height_ || dst_width_ == 0 || dst_height_ == 0) {
        ++next_row_;
        return;
    }
    const int dy = static_cast<int>(static_cast<int64_t>(next_row_) * dst_height_ / src_height_);
    ++next_row_;
    const size_t base = static_cast<size_t>(dy) * dst_width_;
    for (int x = 0; x < src_width_; ++x) {
        const uint8_t* p = row + static_cast<size_t>(x) * channels;
        const uint32_t alpha = channels == 4 ? p[3] : 255u;
        const size_t index = base + static_cast<size_t>(column_map_[static_cast<size_t>(x)]);
        uint64_t* sum = &sums_[index * 4];
        sum[0] += static_cast<uint64_t>(p[0]) * alpha;
        sum[1] += static_cast<uint64_t>(p[1]) * alpha;
        sum[2] += static_cast<uint64_t>(p[2]) * alpha;
        sum[3] += alpha;
        ++counts_[index];
    }
}

std::vector<uint8_t> BoxScaler::finish() const {
    std::vector<uint8_t> out(counts_.size() * 4, 0);
    for (size_t i = 0; i < counts_.size(); ++i) {
        const uint64_t* sum = &sums_[i * 4];
        if (counts_[i] == 0 || sum[3] == 0) {
            continue;  // transparent
        }
        const uint64_t half = sum[3] / 2;
        out[i * 4 + 0] = static_cast<uint8_t>((sum[2] + half) / sum[3]);  // B
        out[i * 4 + 1] = static_cast<uint8_t>((sum[1] + half) / sum[3]);  // G
        out[i * 4 + 2] = static_cast<uint8_t>((sum[0] + half) / sum[3]);  // R
        out[i * 4 + 3] = static_cast<uint8_t>((sum[3] + counts_[i] / 2) / counts_[i]);
    }
    return out;
}

}  // namespace core
