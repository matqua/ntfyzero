// SPDX-License-Identifier: MIT

#include "qr_view.h"

#include "src/libs/qrcode/qrcodegen.h"

namespace view::widgets {

int qr_modules(const std::string& text) {
    if (text.size() > static_cast<size_t>(qrcodegen_BUFFER_LEN_MAX)) {
        return 0;
    }
    const int version = qrcodegen_getMinFitVersion(qrcodegen_Ecc_MEDIUM, text.size());
    const int size = version > 0 ? qrcodegen_version2size(version) : -1;
    return size > 0 ? size : 0;
}

int qr_scale(const std::string& text, int max_px) {
    const int modules = qr_modules(text);
    return modules > 0 ? max_px / modules : 0;
}

lv_obj_t* create_qr(lv_obj_t* parent, const std::string& text, int max_px, int border) {
    const int modules = qr_modules(text);
    const int scale = modules > 0 ? max_px / modules : 0;
    if (scale <= 0) {
        return nullptr;
    }
    auto* box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(box, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(box, border, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

    auto* qr = lv_qrcode_create(box);
    lv_qrcode_set_dark_color(qr, lv_color_black());
    lv_qrcode_set_light_color(qr, lv_color_white());
    lv_qrcode_set_size(qr, modules * scale);
    if (lv_qrcode_update(qr, text.data(), static_cast<uint32_t>(text.size())) != LV_RESULT_OK) {
        lv_obj_delete(box);
        return nullptr;
    }
    return box;
}

}  // namespace view::widgets
