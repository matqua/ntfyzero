// SPDX-License-Identifier: MIT

#include "image_decoder.h"

#include "attachments.h"

#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <exception>
#include <mutex>
#include <new>
#include <optional>
#include <thread>

#include <jpeglib.h>
#include <png.h>

namespace platform {
namespace {

// Decoded-size caps. PNG decodes the whole image at 4 bytes per pixel; progressive JPEGs keep
// every DCT coefficient in memory.
constexpr int64_t kMaxPngPixels = 12'000'000;
constexpr int64_t kMaxJpegPixels = 16'000'000;

std::string too_large(int64_t width, int64_t height) {
    return "Image too large to preview (" + std::to_string(width) + " x " + std::to_string(height) + ")";
}

void finish_preview(core::BoxScaler& scaler, core::ImageSize size, int source_width,
                    int source_height, PreviewImage& out) {
    out.width = size.width;
    out.height = size.height;
    out.source_width = source_width;
    out.source_height = source_height;
    out.pixels = scaler.finish();
}

bool decode_png(const std::string& path, int max_width, int max_height, PreviewImage& out,
                std::string& error) {
    png_image image;
    std::memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path.c_str())) {
        error = std::string("PNG: ") + image.message;
        return false;
    }
    const int width = static_cast<int>(image.width);
    const int height = static_cast<int>(image.height);
    if (static_cast<int64_t>(width) * height > kMaxPngPixels) {
        png_image_free(&image);
        error = too_large(width, height);
        return false;
    }
    image.format = PNG_FORMAT_RGBA;
    std::vector<uint8_t> buffer(PNG_IMAGE_SIZE(image));
    if (!png_image_finish_read(&image, nullptr, buffer.data(), 0, nullptr)) {
        error = std::string("PNG: ") + image.message;
        png_image_free(&image);
        return false;
    }
    const auto size = core::fit_within(width, height, max_width, max_height);
    core::BoxScaler scaler(width, height, size.width, size.height);
    const size_t stride = static_cast<size_t>(width) * 4;
    for (int y = 0; y < height; ++y) {
        scaler.add_row(buffer.data() + stride * static_cast<size_t>(y), 4);
    }
    finish_preview(scaler, size, width, height, out);
    return true;
}

// libjpeg reports fatal errors through error_exit, which must not return: jump back instead.
// Everything that changes between setjmp and longjmp lives in this heap object.
struct JpegContext {
    jpeg_decompress_struct cinfo;
    jpeg_error_mgr error_mgr;
    std::jmp_buf jump;
    char message[JMSG_LENGTH_MAX];
    std::optional<core::BoxScaler> scaler;
    std::vector<uint8_t> row;
};

void jpeg_error_exit(j_common_ptr cinfo) {
    auto* context = static_cast<JpegContext*>(cinfo->client_data);
    (*cinfo->err->format_message)(cinfo, context->message);
    std::longjmp(context->jump, 1);
}

void jpeg_ignore_message(j_common_ptr, int) {}

bool decode_jpeg(std::FILE* file, int max_width, int max_height, PreviewImage& out,
                 std::string& error) {
    auto context = std::make_unique<JpegContext>();
    JpegContext* c = context.get();
    std::memset(&c->cinfo, 0, sizeof(c->cinfo));
    c->message[0] = '\0';
    c->cinfo.err = jpeg_std_error(&c->error_mgr);
    c->error_mgr.error_exit = jpeg_error_exit;
    c->error_mgr.emit_message = jpeg_ignore_message;
    c->cinfo.client_data = c;

    if (setjmp(c->jump)) {
        error = std::string("JPEG: ") + c->message;
        jpeg_destroy_decompress(&c->cinfo);
        return false;
    }
    jpeg_create_decompress(&c->cinfo);  // keeps err and client_data
    jpeg_stdio_src(&c->cinfo, file);
    jpeg_read_header(&c->cinfo, TRUE);

    const int width = static_cast<int>(c->cinfo.image_width);
    const int height = static_cast<int>(c->cinfo.image_height);
    if (static_cast<int64_t>(width) * height > kMaxJpegPixels) {
        jpeg_destroy_decompress(&c->cinfo);
        error = too_large(width, height);
        return false;
    }
    // Let libjpeg shrink by 1/2, 1/4 or 1/8 while still covering the preview size.
    const auto target = core::fit_within(width, height, max_width, max_height);
    unsigned denom = 1;
    for (unsigned d : {8u, 4u, 2u}) {
        if (width / static_cast<int>(d) >= target.width && height / static_cast<int>(d) >= target.height) {
            denom = d;
            break;
        }
    }
    c->cinfo.scale_num = 1;
    c->cinfo.scale_denom = denom;
    c->cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&c->cinfo);

    const int out_width = static_cast<int>(c->cinfo.output_width);
    const int out_height = static_cast<int>(c->cinfo.output_height);
    const int channels = c->cinfo.output_components;
    const auto size = core::fit_within(out_width, out_height, max_width, max_height);
    c->scaler.emplace(out_width, out_height, size.width, size.height);
    c->row.resize(static_cast<size_t>(out_width) * static_cast<size_t>(channels));
    while (c->cinfo.output_scanline < c->cinfo.output_height) {
        JSAMPROW rows[1] = {c->row.data()};
        jpeg_read_scanlines(&c->cinfo, rows, 1);
        c->scaler->add_row(c->row.data(), channels);
    }
    jpeg_finish_decompress(&c->cinfo);
    jpeg_destroy_decompress(&c->cinfo);
    finish_preview(*c->scaler, size, width, height, out);
    return true;
}

}  // namespace

bool decode_preview(const std::string& path,
                    int max_width,
                    int max_height,
                    PreviewImage& out,
                    std::string& error) {
    std::FILE* file = std::fopen(path.c_str(), "rb");
    if (!file) {
        error = "Cannot open the downloaded file";
        return false;
    }
    char head[8] = {};
    const size_t got = std::fread(head, 1, sizeof(head), file);
    const auto format = core::sniff_image_format(std::string_view(head, got));
    bool ok = false;
    try {
        if (format == core::ImageFormat::Jpeg) {
            std::rewind(file);
            ok = decode_jpeg(file, max_width, max_height, out, error);
        } else if (format == core::ImageFormat::Png) {
            std::fclose(file);
            file = nullptr;
            ok = decode_png(path, max_width, max_height, out, error);
        } else {
            error = "Not a PNG or JPEG image";
        }
    } catch (const std::bad_alloc&) {
        error = "Not enough memory to preview this image";
        ok = false;
    }
    if (file) {
        std::fclose(file);
    }
    return ok;
}

struct PreviewLoader::State {
    std::mutex mutex;
    bool done{false};
    bool ok{false};
    PreviewImage image;
    std::string error;
};

void PreviewLoader::start(const std::string& path, int max_width, int max_height) {
    auto state = std::make_shared<State>();
    state_ = state;
    auto work = [state, path, max_width, max_height] {
        PreviewImage image;
        std::string error;
        bool ok = false;
        try {
            ok = decode_preview(path, max_width, max_height, image, error);
        } catch (const std::exception& e) {
            error = e.what();
        }
        std::lock_guard<std::mutex> lock(state->mutex);
        state->ok = ok;
        state->image = std::move(image);
        state->error = std::move(error);
        state->done = true;
    };
    try {
        std::thread(std::move(work)).detach();
    } catch (const std::exception& e) {
        std::lock_guard<std::mutex> lock(state->mutex);
        state->error = e.what();
        state->done = true;
    }
}

bool PreviewLoader::running() const {
    if (!state_) {
        return false;
    }
    std::lock_guard<std::mutex> lock(state_->mutex);
    return !state_->done;
}

bool PreviewLoader::take(bool& ok, PreviewImage& image, std::string& error) {
    if (!state_) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (!state_->done) {
            return false;
        }
        ok = state_->ok;
        image = std::move(state_->image);
        error = std::move(state_->error);
    }
    state_.reset();
    return true;
}

}  // namespace platform
