/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "tabbar.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "theme.h"

namespace view::widgets {
namespace {

constexpr std::array<const char*, 4> kTabs = {"1 Status", "2 Tweaks", "3 Sets", "4 Measure"};

} // namespace

TabBar::TabBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void TabBar::build() {
    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), kNavBarHeight);
    lv_obj_align(core_obj_, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);

    const lv_font_t* font = assets_.load_standard_font(11);
    const int width = kScreenWidth / static_cast<int>(tabs_.size());
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        auto* tab = lv_label_create(core_obj_);
        lv_label_set_text(tab, kTabs[i]);
        lv_obj_set_style_text_font(tab, font ? font : &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_align(tab, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_size(tab, width - 4, kNavBarHeight - 4);
        lv_obj_set_pos(tab, static_cast<int>(i) * width + 2, 2);
        lv_obj_set_style_radius(tab, 3, 0);
        lv_obj_set_style_pad_top(tab, 1, 0);
        tabs_[i] = tab;
    }
    apply_theme();
}

void TabBar::apply_theme() {
    if (!core_obj_) {
        return;
    }
    const auto colors = view::palette(view_model_.is_dark_mode());
    const auto active = static_cast<std::size_t>(view_model_.current_page());
    lv_obj_set_style_bg_color(core_obj_, colors.bar, 0);
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        const bool selected = i == active;
        lv_obj_set_style_bg_color(tabs_[i], colors.primary, 0);
        lv_obj_set_style_bg_opa(tabs_[i], selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(tabs_[i], selected ? lv_color_white() : colors.text, 0);
    }
}

} // namespace view::widgets
