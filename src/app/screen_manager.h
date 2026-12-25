/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// Shows one page at a time. The screen manager watches the base view model's
// current page, creates the screen of the page that is asked for, loads it,
// and then deletes the screen it replaces.
//
// A page is often asked for from inside a key handler of the screen that is
// about to go, so the switch is not made at once. request_page() only notes
// the page, and the switch follows on LVGL's next round (lv_async_call).
// Several requests before that round make one switch, to the page asked for
// last.
//
// This module comes from the CardputerZero app template and was fitted to this
// app's pages.

#pragma once

#include "asset_manager.h"
#include "base_screen.h"
#include "base_viewmodel.h"
#include "power_viewmodel.h"
#include "lvgl.h"

#include <memory>

namespace app {

class ScreenManager {
public:
    ScreenManager(viewmodel::BaseViewModel& view_model,
                  viewmodel::PowerViewModel& power,
                  AssetManager& assets);
    ~ScreenManager();

    ScreenManager(const ScreenManager&) = delete;
    ScreenManager& operator=(const ScreenManager&) = delete;

    // Starts watching the current page, which loads the first screen. A second
    // call does nothing.
    void start();
    // Notes the page to show. The switch follows on LVGL's next round.
    void request_page(model::AppPage page);
    // Makes the switch that was noted. Public for the function that LVGL calls
    // back; nothing else calls it.
    void flush_requested_page();
    // Forwards a key to the visible screen; true when it was used.
    bool dispatch_key(uint32_t key);

private:
    viewmodel::BaseViewModel& view_model_;
    viewmodel::PowerViewModel& power_;
    AssetManager& assets_;
    std::unique_ptr<screen::BaseScreen> current_screen_;
    lv_observer_t* page_observer_ = nullptr;
    // The page asked for last and the page whose screen is loaded. They differ
    // from a request until its switch.
    model::AppPage requested_page_ = model::AppPage::Dashboard;
    model::AppPage loaded_page_ = model::AppPage::Dashboard;
    // True while a switch waits for LVGL's next round.
    bool page_switch_scheduled_ = false;
};

} // namespace app
