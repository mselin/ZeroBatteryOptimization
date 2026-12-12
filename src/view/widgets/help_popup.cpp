/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "help_popup.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "theme.h"

namespace view::widgets {
namespace {

struct HelpText {
    const char* title;
    const char* keys;
    const char* actions;
};

constexpr const char* kGlobalKeys = "1 2 3 4\n5 - 9\n0\nT\nESC / hold ESC";
constexpr const char* kGlobalActions =
    "Status, Tweaks, Sets, Measure\nApply a set (asks first)\nRestore all (asks first)\n"
    "Light / dark\nBack / quit";

HelpText help_for(model::AppPage page) {
    switch (page) {
        case model::AppPage::Tweaks:
            return {"Tweaks",
                    "UP / DOWN\nSPACE\nENTER\nA  /  U\nLEFT / RIGHT\nS\nX",
                    "Move\nTick or untick the row\nToggle this row now\nApply / undo ticked rows\n"
                    "Pick governor (on its row)\nSave ticked rows as a set\nClear ticks"};
        case model::AppPage::Sets:
            return {"Sets",
                    "UP / DOWN\nENTER\nL\nS\n5 - 9, 0",
                    "Move\nApply the set\nLoad set into the ticks\nSave ticks into a custom slot\n"
                    "Work from every page"};
        case model::AppPage::Measure:
            return {"Measure",
                    "ENTER\nC",
                    "Start / stop a 30 s average\nClear results\n\nRun once before and once\n"
                    "after a change to compare."};
        case model::AppPage::Dashboard:
        default:
            return {"Keys", kGlobalKeys, kGlobalActions};
    }
}

} // namespace

HelpPopup::HelpPopup(lv_obj_t* parent,
                     viewmodel::BaseViewModel& view_model,
                     app::AssetManager& assets)
    : BaseWidgets(parent), view_model_(view_model), assets_(assets) {}

void HelpPopup::build() {
    if (core_obj_ || !parent_) {
        return;
    }
    core_obj_ = lv_obj_create(parent_);
    lv_obj_remove_style_all(core_obj_);
    lv_obj_set_size(core_obj_, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(core_obj_, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(core_obj_, LV_OPA_50, 0);
    lv_obj_clear_flag(core_obj_, LV_OBJ_FLAG_SCROLLABLE);

    panel_ = lv_obj_create(core_obj_);
    lv_obj_remove_style_all(panel_);
    lv_obj_set_size(panel_, 304, 156);
    lv_obj_center(panel_);
    lv_obj_set_style_radius(panel_, 6, 0);
    lv_obj_set_style_bg_opa(panel_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(panel_, 1, 0);
    lv_obj_clear_flag(panel_, LV_OBJ_FLAG_SCROLLABLE);

    const lv_font_t* title_font = assets_.load_standard_font(13);
    const lv_font_t* key_font = assets_.load_standard_font(11);
    const lv_font_t* action_font = assets_.load_standard_font(11, app::StandardFontWeight::Regular);

    title_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(title_, title_font ? title_font : &lv_font_montserrat_14, 0);
    lv_obj_align(title_, LV_ALIGN_TOP_LEFT, 10, 6);

    keys_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(keys_, key_font ? key_font : &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_line_space(keys_, 2, 0);
    lv_obj_set_width(keys_, 96);
    lv_obj_align(keys_, LV_ALIGN_TOP_LEFT, 10, 28);

    actions_ = lv_label_create(panel_);
    lv_obj_set_style_text_font(actions_, action_font ? action_font : &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_line_space(actions_, 2, 0);
    lv_obj_set_width(actions_, 186);
    lv_obj_align(actions_, LV_ALIGN_TOP_LEFT, 108, 28);

    hide();
}

void HelpPopup::show(model::AppPage page) {
    if (!core_obj_) {
        build();
    }
    const auto text = help_for(page);
    const auto colors = view::palette(view_model_.is_dark_mode());
    lv_obj_set_style_bg_color(panel_, colors.surface, 0);
    lv_obj_set_style_border_color(panel_, colors.border, 0);
    lv_obj_set_style_text_color(title_, colors.text, 0);
    lv_obj_set_style_text_color(keys_, colors.primary, 0);
    lv_obj_set_style_text_color(actions_, colors.text, 0);
    lv_label_set_text_fmt(title_, "%s  -  H or ESC closes", text.title);
    lv_label_set_text(keys_, text.keys);
    lv_label_set_text(actions_, text.actions);
    lv_obj_move_foreground(core_obj_);
    lv_obj_remove_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

void HelpPopup::hide() {
    if (core_obj_ && lv_obj_is_valid(core_obj_)) {
        lv_obj_add_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
    }
}

bool HelpPopup::visible() const {
    return core_obj_ && lv_obj_is_valid(core_obj_) &&
           !lv_obj_has_flag(core_obj_, LV_OBJ_FLAG_HIDDEN);
}

} // namespace view::widgets
