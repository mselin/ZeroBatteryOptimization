/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "confirm_dialog.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "theme.h"

namespace view::widgets {

ConfirmDialog::ConfirmDialog(lv_obj_t* parent,
                             viewmodel::BaseViewModel& view_model,
                             app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void ConfirmDialog::build() {
    if (core_obj_ || !parent_) {
        return;
    }
    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_60, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);

    panel_ = lv_obj_create(core_obj_);
    lv_obj_remove_style_all(panel_);
    lv_obj_set_size(panel_, 296, 140);
    lv_obj_center(panel_);
    lv_obj_set_style_radius(panel_, 6, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);

    const lv_font_t* title_font = assets_.load_standard_font(14);
    const lv_font_t* body_font = assets_.load_standard_font(12, app::StandardFontWeight::Regular);
    const lv_font_t* footer_font = assets_.load_standard_font(11);

    title_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(title_, title_font ? title_font : &lv_font_montserrat_14, 0);
    lv_label_set_long_mode(title_, LV_LABEL_LONG_CLIP);
    lv_obj_set_size(title_, 276, 18);
    lv_obj_align(title_, LV_ALIGN_TOP_LEFT, 10, 7);

    body_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(body_, body_font ? body_font : &lv_font_montserrat_12, 0);
    lv_label_set_long_mode(body_, LV_LABEL_LONG_WRAP);
    lv_obj_set_size(body_, 276, 82);
    lv_obj_align(body_, LV_ALIGN_TOP_LEFT, 10, 29);

    footer_ = lv_label_create(panel_);
    lv_label_set_text(footer_, "ENTER  Confirm        ESC  Cancel");
    lv_obj_set_style_text_font(footer_, footer_font ? footer_font : &lv_font_montserrat_12, 0);
    lv_obj_align(footer_, LV_ALIGN_BOTTOM_LEFT, 10, -7);

    hide();
}

void ConfirmDialog::show(const std::string& title,
                         const std::string& body,
                         std::function<void()> on_confirm) {
    if (!core_obj_) {
        build();
    }
    on_confirm_ = std::move(on_confirm);
    const auto colors = view::palette(view_model_.is_dark_mode());
    lv_obj_set_style_bg_color(panel_, colors.surface, 0);
    lv_obj_set_style_border_color(panel_, colors.warning, 0);
    lv_obj_set_style_text_color(title_, colors.text, 0);
    lv_obj_set_style_text_color(body_, colors.text, 0);
    lv_obj_set_style_text_color(footer_, colors.primary, 0);
    lv_label_set_text(title_, title.c_str());
    lv_label_set_text(body_, body.c_str());
    lv_obj_move_foreground(core_obj_);
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void ConfirmDialog::accept() {
    auto action = std::move(on_confirm_);
    hide();
    if (action) {
        action();
    }
}

void ConfirmDialog::hide() {
    on_confirm_ = nullptr;
    if (core_obj_ && lv_obj_is_valid(core_obj_)) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool ConfirmDialog::visible() const {
    return core_obj_ && lv_obj_is_valid(core_obj_) &&
           !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

} // namespace view::widgets
