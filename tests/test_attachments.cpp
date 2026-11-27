// SPDX-License-Identifier: MIT
// Attachment rules, image format detection and the box downscaler.

#include "test_harness.h"

#include "attachments.h"

#include <string>
#include <vector>

using namespace core;

namespace {

Attachment attachment(const std::string& name, const std::string& type, int64_t size,
                      UnixTime expires = 0) {
    Attachment a;
    a.name = name;
    a.type = type;
    a.size = size;
    a.expires = expires;
    a.url = "https://ntfy.sh/file/abc";
    return a;
}

}  // namespace

TEST(attachments_sniff_format) {
    const std::string png("\x89PNG\r\n\x1a\n\0\0", 10);
    const std::string jpeg("\xff\xd8\xff\xe0", 4);
    CHECK(sniff_image_format(png) == ImageFormat::Png);
    CHECK(sniff_image_format(jpeg) == ImageFormat::Jpeg);
    CHECK(sniff_image_format(png.substr(0, 7)) == ImageFormat::Unknown);
    CHECK(sniff_image_format("GIF89a") == ImageFormat::Unknown);
    CHECK(sniff_image_format("") == ImageFormat::Unknown);
}

TEST(attachments_expected_format) {
    CHECK(expected_image_format(attachment("a.bin", "image/png", 1)) == ImageFormat::Png);
    CHECK(expected_image_format(attachment("a", "IMAGE/JPEG; q=1", 1)) == ImageFormat::Jpeg);
    CHECK(expected_image_format(attachment("a.png", "image/gif", 1)) == ImageFormat::Unknown);
    CHECK(expected_image_format(attachment("Photo.JPG", "", 1)) == ImageFormat::Jpeg);
    CHECK(expected_image_format(attachment("x.jpeg", "application/octet-stream", 1)) ==
          ImageFormat::Jpeg);
    CHECK(expected_image_format(attachment("notes.txt", "", 1)) == ImageFormat::Unknown);
}

TEST(attachments_state) {
    const int64_t limit = 1000;
    CHECK(attachment_state(attachment("a.png", "image/png", 1000), limit, 50) ==
          AttachmentState::Preview);
    CHECK(attachment_state(attachment("a.png", "image/png", 0), limit, 50) ==
          AttachmentState::Preview);  // unknown size: the download enforces the limit
    CHECK(attachment_state(attachment("a.png", "image/png", 1001), limit, 50) ==
          AttachmentState::TooLarge);
    CHECK(attachment_state(attachment("a.png", "image/png", 10, 50), limit, 50) ==
          AttachmentState::Expired);
    CHECK(attachment_state(attachment("a.png", "image/png", 10, 51), limit, 50) ==
          AttachmentState::Preview);
    CHECK(attachment_state(attachment("a.pdf", "application/pdf", 10), limit, 50) ==
          AttachmentState::NotImage);
    auto no_url = attachment("a.png", "image/png", 10);
    no_url.url.clear();
    CHECK(attachment_state(no_url, limit, 50) == AttachmentState::NoUrl);
    // A limit of 0 turns previews off, including for files of unknown size.
    CHECK(attachment_state(attachment("a.png", "image/png", 0), 0, 50) ==
          AttachmentState::PreviewsOff);
    CHECK(attachment_state(attachment("a.pdf", "application/pdf", 10), 0, 50) ==
          AttachmentState::NotImage);
}

TEST(attachments_file_name_is_stable_and_distinct) {
    const auto a = attachment_file_name("https://ntfy.sh t", "id1");
    CHECK_EQ(a, attachment_file_name("https://ntfy.sh t", "id1"));
    CHECK(a != attachment_file_name("https://ntfy.sh t", "id2"));
    CHECK(a != attachment_file_name("https://ntfy.sh u", "id1"));
    CHECK_EQ(a.size(), 16u);
}

TEST(attachments_fit_within) {
    auto s = fit_within(100, 50, 320, 170);
    CHECK_EQ(s.width, 100);  // never enlarged
    CHECK_EQ(s.height, 50);
    s = fit_within(4000, 3000, 320, 170);
    CHECK_EQ(s.height, 170);
    CHECK_EQ(s.width, 227);
    s = fit_within(3000, 1000, 300, 170);
    CHECK_EQ(s.width, 300);
    CHECK_EQ(s.height, 100);
    s = fit_within(10000, 1, 100, 100);
    CHECK_EQ(s.width, 100);
    CHECK_EQ(s.height, 1);
    s = fit_within(0, 10, 100, 100);
    CHECK_EQ(s.width, 0);
}

TEST(attachments_box_scaler_averages_rgb) {
    // 4x2 RGB image to 2x1: each output pixel averages a 2x2 block.
    BoxScaler scaler(4, 2, 2, 1);
    const uint8_t row0[] = {0, 0, 0, 100, 100, 100, 255, 0, 0, 255, 0, 0};
    const uint8_t row1[] = {100, 100, 100, 0, 0, 0, 0, 0, 255, 0, 0, 255};
    scaler.add_row(row0, 3);
    scaler.add_row(row1, 3);
    const auto out = scaler.finish();
    CHECK_EQ(out.size(), 8u);
    // B, G, R, A
    CHECK_EQ(int(out[0]), 50);
    CHECK_EQ(int(out[1]), 50);
    CHECK_EQ(int(out[2]), 50);
    CHECK_EQ(int(out[3]), 255);
    CHECK_EQ(int(out[4]), 128);  // half blue
    CHECK_EQ(int(out[5]), 0);
    CHECK_EQ(int(out[6]), 128);  // half red
    CHECK_EQ(int(out[7]), 255);
}

TEST(attachments_box_scaler_alpha_is_premultiplied) {
    // A transparent pixel does not darken its opaque neighbour.
    BoxScaler scaler(2, 1, 1, 1);
    const uint8_t row[] = {255, 255, 255, 255, 0, 0, 0, 0};
    scaler.add_row(row, 4);
    const auto out = scaler.finish();
    CHECK_EQ(int(out[0]), 255);
    CHECK_EQ(int(out[2]), 255);
    CHECK_EQ(int(out[3]), 128);
    // Fully transparent stays transparent black.
    BoxScaler clear(1, 1, 1, 1);
    const uint8_t none[] = {10, 20, 30, 0};
    clear.add_row(none, 4);
    const auto out2 = clear.finish();
    CHECK_EQ(int(out2[3]), 0);
    CHECK_EQ(int(out2[0]), 0);
}

TEST(attachments_box_scaler_identity_and_extra_rows) {
    BoxScaler scaler(2, 1, 2, 1);
    const uint8_t row[] = {1, 2, 3, 4, 5, 6};
    scaler.add_row(row, 3);
    scaler.add_row(row, 3);  // ignored: beyond the source height
    CHECK_EQ(scaler.rows_added(), 2);
    const auto out = scaler.finish();
    CHECK_EQ(int(out[0]), 3);
    CHECK_EQ(int(out[2]), 1);
    CHECK_EQ(int(out[4]), 6);
    CHECK_EQ(int(out[6]), 4);
}
