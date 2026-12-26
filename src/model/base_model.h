/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * What the app as a whole is showing: which page is open and whether the dark
 * theme is on. The base view model keeps one BaseModel and publishes changes
 * to the views; the state of the power tweaks is in power_model.h.
 *
 * Nothing here is stored or loaded. The application reads the theme from its
 * configuration at start and saves it when it changes.
 */

#pragma once

namespace model {

// The pages. The numbers are part of the interface: keys 4 to 7 open pages
// 0 to 3, and the open page travels to the views as this number.
enum class AppPage {
    Dashboard = 0,
    Tweaks    = 1,
    Sets      = 2,
    Measure   = 3,
};

constexpr int kPageCount = 4;

class BaseModel {
public:
    const char* app_title() const { return "Battery Opt"; }

    bool dark_mode() const { return dark_mode_; }
    void set_dark_mode(bool enabled) { dark_mode_ = enabled; }

    AppPage current_page() const { return current_page_; }
    void set_current_page(AppPage page) { current_page_ = page; }

private:
    bool dark_mode_ = true;
    AppPage current_page_ = AppPage::Dashboard;
};

} // namespace model
