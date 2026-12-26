/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// What the four pages have in common: the title bar at the top, the tab bar at
// the bottom, and between them the content area that a page fills. The pages
// derive from BaseScreen: dashboard_screen.h (shown as "Status"),
// tweaks_screen.h, sets_screen.h and measure_screen.h.
//
// The screen manager creates the screen of the page that is opened, loads its
// root() and then deletes the screen it replaces. So a screen keeps nothing
// that has to outlive it: what it shows is in the two view models, and so is
// the row its cursor is on.
//
// A screen draws what the view models hold. From init() on it redraws when the
// power view model's revision changes and when the theme is switched. The key
// controller in app.cpp gives a key to the open screen first, already mapped
// (lower case, arrows for F X Z C); a key that on_key() does not use then goes
// to the keys that work on every page.
//
// This module comes from the CardputerZero app template and was fitted to this
// app's pages.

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

// The content area is what the two bars leave of the screen, and the hint line
// takes the last kHintHeight of it. Both in pixels.
constexpr int kContentHeight = view::kScreenHeight - view::kTitleBarHeight - view::kNavBarHeight;
constexpr int kHintHeight = 16;

class BaseScreen {
public:
    BaseScreen(viewmodel::BaseViewModel& view_model,
               viewmodel::PowerViewModel& power,
               app::AssetManager& assets);
    virtual ~BaseScreen();

    BaseScreen(const BaseScreen&) = delete;
    BaseScreen& operator=(const BaseScreen&) = delete;

    // Builds the bars and the page's content, and starts the redraws. A page
    // calls it at the end of its own constructor: build_content() and
    // refresh() are virtual, and BaseScreen's constructor cannot reach them.
    void init();
    // The LVGL screen to load. Null until init() has run.
    lv_obj_t* root() const;

    // Returns true when the key was used.
    virtual bool on_key(uint32_t key) = 0;

protected:
    // What a page provides. build_content() creates the page's objects once;
    // refresh() gives them their texts and colours.
    virtual void build_content(lv_obj_t* content) = 0;
    // Redraw from the view models; called on every change and theme switch.
    // It sets every text and every colour again, which is how a theme switch
    // reaches objects that are not bound to the theme.
    virtual void refresh() = 0;

    // What a page builds and draws with.
    viewmodel::BaseViewModel& view_model();
    viewmodel::PowerViewModel& power();
    app::AssetManager& assets();
    view::ThemePalette colors() const;

    // The app's font in this size, or a built-in LVGL font of about that size
    // when it cannot be loaded.
    const lv_font_t* font(uint32_t size, bool bold = false);
    // An empty label at x, y. With a width the text is clipped to it.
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

} // namespace screen
