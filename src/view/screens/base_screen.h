/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_viewmodel.h"
#include "power_viewmodel.h"
#include "tabbar.h"
#include "theme.h"
#include "titlebar.h"
#include "lvgl.h"

#include <memory>

namespace app {
class AssetManager;
}

namespace screen {

// Logical keys the screens understand (the app maps aliases onto these).
constexpr uint32_t kKeySpace = ' ';

class BaseScreen {
public:
    BaseScreen(viewmodel::BaseViewModel& view_model,
               viewmodel::PowerViewModel& power,
               app::AssetManager& assets);
    virtual ~BaseScreen();

    BaseScreen(const BaseScreen&) = delete;
    BaseScreen& operator=(const BaseScreen&) = delete;

    void init();
    lv_obj_t* root() const;

    // Returns true when the key was used.
    virtual bool on_key(uint32_t key) = 0;

protected:
    virtual void build_content(lv_obj_t* content) = 0;
    // Redraw from the view models; called on every change and theme switch.
    virtual void refresh() = 0;

    viewmodel::BaseViewModel& view_model();
    viewmodel::PowerViewModel& power();
    app::AssetManager& assets();
    view::ThemePalette colors() const;

    const lv_font_t* font(uint32_t size, bool bold = false);
    lv_obj_t* make_label(lv_obj_t* parent, uint32_t size, bool bold, int x, int y, int width = 0);
    // One-line key hint at the bottom of the content area.
    lv_obj_t* make_hint(lv_obj_t* parent);

private:
    static void changed_cb(lv_observer_t* observer, lv_subject_t* subject);

    viewmodel::BaseViewModel& view_model_;
    viewmodel::PowerViewModel& power_;
    app::AssetManager& assets_;
    lv_obj_t* root_{nullptr};
    lv_obj_t* content_{nullptr};
    lv_observer_t* revision_observer_{nullptr};
    lv_observer_t* theme_observer_{nullptr};
    std::unique_ptr<view::widgets::TitleBar> title_bar_;
    std::unique_ptr<view::widgets::TabBar> tab_bar_;
};

constexpr int kContentHeight = view::kScreenHeight - view::kTitleBarHeight - view::kNavBarHeight;
constexpr int kHintHeight = 16;

} // namespace screen
