/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "asset_manager.h"
#include "base_screen.h"
#include "base_viewmodel.h"
#include "power_viewmodel.h"
#include "lvgl.h"

#include <memory>

namespace app {

// Owns the visible screen and swaps it when the current page changes.
class ScreenManager {
public:
    ScreenManager(viewmodel::BaseViewModel& view_model,
                  viewmodel::PowerViewModel& power,
                  AssetManager& assets);
    ~ScreenManager();

    ScreenManager(const ScreenManager&) = delete;
    ScreenManager& operator=(const ScreenManager&) = delete;

    void start();
    void request_page(model::AppPage page);
    void flush_requested_page();
    // Forwards a key to the visible screen; true when it was used.
    bool dispatch_key(uint32_t key);

private:
    viewmodel::BaseViewModel& view_model_;
    viewmodel::PowerViewModel& power_;
    AssetManager& assets_;
    std::unique_ptr<screen::BaseScreen> current_screen_;
    lv_observer_t* page_observer_ = nullptr;
    model::AppPage requested_page_ = model::AppPage::Dashboard;
    model::AppPage loaded_page_ = model::AppPage::Dashboard;
    bool page_switch_scheduled_ = false;
};

} // namespace app
