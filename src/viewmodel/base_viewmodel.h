/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

// What the app as a whole is showing, published to the views: the title, the
// theme, the open page and the wish to quit. The application creates one
// BaseViewModel and hands it to the key controller, the screen manager, the
// screens and the widgets. The state of the power tweaks is in
// power_viewmodel.h.
//
// Each value is an LVGL subject. A view binds to it or observes it and is told
// when the value changes, so nothing here knows a view. A change comes in
// through one of the setters, which keep the BaseModel and the subject in
// step.
//
// Nothing is stored or loaded here. The application sets the theme from its
// configuration at start, and observes the subjects to save a new theme and to
// end the main loop.
//
// This module comes from the CardputerZero app template and was fitted to this
// app's pages.

#pragma once

#include "subjects.h"
#include "base_model.h"

#include "lvgl.h"

namespace viewmodel {

class BaseViewModel {
public:
    BaseViewModel();
    ~BaseViewModel();

    BaseViewModel(const BaseViewModel&) = delete;
    BaseViewModel& operator=(const BaseViewModel&) = delete;

    // What the views bind to or observe. The open page travels as the number
    // of its model::AppPage.
    lv_subject_t* title_subject();
    lv_subject_t* dark_mode_subject();
    lv_subject_t* current_page_subject();
    lv_subject_t* quit_requested_subject();

    bool is_dark_mode() const;
    void set_dark_mode(bool enabled);
    void toggle_dark_mode();

    model::AppPage current_page() const;
    void show_page(model::AppPage page);
    // Only raises the subject. The application observes it and ends its loop.
    void request_quit();

private:
    model::BaseModel model_;
    reactive::StringSubject<32> title_subject_;
    reactive::BoolSubject dark_mode_subject_;
    reactive::IntSubject current_page_subject_;
    reactive::BoolSubject quit_requested_subject_;
};

} // namespace viewmodel
