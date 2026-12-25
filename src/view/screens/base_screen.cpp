/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "base_screen.h"

#include "asset_manager.h"
#include "bindings.h"

namespace screen {

BaseScreen::BaseScreen(viewmodel::BaseViewModel& view_model,
                       viewmodel::PowerViewModel& power,
                       app::AssetManager& assets)
    : view_model_(view_model), power_(power), assets_(assets) {}

BaseScreen::~BaseScreen() {
    if (revision_observer_) {
        lv_observer_remove(revision_observer_);
    }
    if (theme_observer_) {
        lv_observer_remove(theme_observer_);
    }
    title_bar_.reset();
    tab_bar_.reset();

    if (root_ && lv_obj_is_valid(root_)) {
        lv_obj_delete(root_);
    }
}

void BaseScreen::init() {
    if (root_) {
        return;
    }

    root_ = lv_obj_create(nullptr);
    lv_obj_remove_style_all(root_);
    lv_obj_clear_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(root_, view::kScreenWidth, view::kScreenHeight);
    reactive::bind_theme(root_, view_model_.dark_mode_subject(), reactive::ThemeRole::Screen);

    title_bar_ = std::make_unique<view::widgets::TitleBar>(root_, view_model_, assets_);
    title_bar_->build();

    tab_bar_ = std::make_unique<view::widgets::TabBar>(root_, view_model_, assets_);
    tab_bar_->build();

    content_ = lv_obj_create(root_);
    lv_obj_remove_style_all(content_);
    lv_obj_set_size(content_, LV_PCT(100), kContentHeight);
    lv_obj_align(content_, LV_ALIGN_TOP_MID, 0, view::kTitleBarHeight);
    lv_obj_clear_flag(content_, LV_OBJ_FLAG_SCROLLABLE);
    reactive::bind_theme(content_, view_model_.dark_mode_subject(), reactive::ThemeRole::Surface);

    build_content(content_);

    // Both observers fire once on registration, which does the first refresh.
    revision_observer_ = lv_subject_add_observer(power_.revision_subject(), changed_cb, this);
    theme_observer_ = lv_subject_add_observer(view_model_.dark_mode_subject(), changed_cb, this);
}

lv_obj_t* BaseScreen::root() const {
    return root_;
}

viewmodel::BaseViewModel& BaseScreen::view_model() {
    return view_model_;
}

viewmodel::PowerViewModel& BaseScreen::power() {
    return power_;
}

app::AssetManager& BaseScreen::assets() {
    return assets_;
}

view::ThemePalette BaseScreen::colors() const {
    return view::palette(view_model_.is_dark_mode());
}

const lv_font_t* BaseScreen::font(uint32_t size, bool bold) {
    const lv_font_t* loaded = assets_.load_standard_font(
        size, bold ? app::StandardFontWeight::Bold : app::StandardFontWeight::Regular);
    if (loaded) {
        return loaded;
    }
    return size >= 16 ? &lv_font_montserrat_18 : size >= 13 ? &lv_font_montserrat_14
                                                            : &lv_font_montserrat_12;
}

lv_obj_t* BaseScreen::make_label(lv_obj_t* parent, uint32_t size, bool bold, int x, int y, int width) {
    auto* label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font(size, bold), 0);
    lv_obj_set_pos(label, x, y);
    if (width > 0) {
        lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
        lv_obj_set_width(label, width);
    }
    lv_label_set_text(label, "");
    return label;
}

lv_obj_t* BaseScreen::make_hint(lv_obj_t* parent) {
    auto* hint = make_label(parent, 10, false, 6, kContentHeight - kHintHeight + 1,
                            view::kScreenWidth - 12);
    lv_obj_set_height(hint, kHintHeight - 2);
    return hint;
}

void BaseScreen::changed_cb(lv_observer_t* observer, lv_subject_t*) {
    auto* self = static_cast<BaseScreen*>(lv_observer_get_user_data(observer));
    if (self && self->content_) {
        self->tab_bar_->apply_theme();
        self->refresh();
    }
}

} // namespace screen
