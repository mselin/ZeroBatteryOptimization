/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "screen_manager.h"

#include "dashboard_screen.h"
#include "measure_screen.h"
#include "sets_screen.h"
#include "tweaks_screen.h"

namespace app {

ScreenManager::ScreenManager(viewmodel::BaseViewModel& view_model,
                             viewmodel::PowerViewModel& power,
                             AssetManager& assets)
    : view_model_(view_model), power_(power), assets_(assets) {
}

namespace {

// What LVGL calls on its next round to make the switch.
void flush_requested_page_async(void* user_data) {
    auto* manager = static_cast<ScreenManager*>(user_data);
    if (manager) {
        manager->flush_requested_page();
    }
}

} // namespace

ScreenManager::~ScreenManager() {
    lv_async_call_cancel(flush_requested_page_async, this);
    if (page_observer_) {
        lv_observer_remove(page_observer_);
    }
}

namespace {

// Passes a change of the current page on as a request.
void current_page_observer(lv_observer_t* observer, lv_subject_t* subject) {
    auto* manager = static_cast<ScreenManager*>(lv_observer_get_user_data(observer));
    if (manager) {
        manager->request_page(static_cast<model::AppPage>(lv_subject_get_int(subject)));
    }
}

} // namespace

void ScreenManager::start() {
    if (page_observer_) {
        return;
    }
    // Adding the observer fires it once, which loads the first screen.
    page_observer_ = lv_subject_add_observer(view_model_.current_page_subject(),
                                             current_page_observer,
                                             this);
}

void ScreenManager::request_page(model::AppPage page) {
    requested_page_ = page;
    if (!page_switch_scheduled_) {
        // Deferred: a screen must not be destroyed from inside its own key handler.
        page_switch_scheduled_ = lv_async_call(flush_requested_page_async, this) == LV_RESULT_OK;
    }
}

void ScreenManager::flush_requested_page() {
    page_switch_scheduled_ = false;
    if (current_screen_ && requested_page_ == loaded_page_) {
        return;
    }

    std::unique_ptr<screen::BaseScreen> next;
    switch (requested_page_) {
        case model::AppPage::Tweaks:
            next = std::make_unique<screen::TweaksScreen>(view_model_, power_, assets_);
            break;
        case model::AppPage::Sets:
            next = std::make_unique<screen::SetsScreen>(view_model_, power_, assets_);
            break;
        case model::AppPage::Measure:
            next = std::make_unique<screen::MeasureScreen>(view_model_, power_, assets_);
            break;
        case model::AppPage::Dashboard:
        default:
            next = std::make_unique<screen::DashboardScreen>(view_model_, power_, assets_);
            break;
    }
    if (!next->root()) {
        return;
    }
    lv_screen_load(next->root());
    current_screen_ = std::move(next); // the old screen deletes its objects here
    loaded_page_ = requested_page_;
}

bool ScreenManager::dispatch_key(uint32_t key) {
    return current_screen_ && current_screen_->on_key(key);
}

} // namespace app
