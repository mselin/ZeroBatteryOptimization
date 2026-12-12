/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

namespace model {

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
