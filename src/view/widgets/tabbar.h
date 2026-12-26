/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The strip at the bottom of every page: the names of the four pages and
 * "Help", each with a tick that points at the key below the screen which
 * opens it (4 to 8). The open page is highlighted.
 *
 * Every screen builds a tab bar of its own (base_screen.cpp) and calls
 * apply_theme() when the theme or anything else on the page changes. The bar
 * only shows state: the keys belong to the key controller (app.cpp).
 */

#pragma once

#include "base_widget.h"
#include "lvgl.h"

#include <array>

namespace app {
class AssetManager;
}

namespace viewmodel {
class BaseViewModel;
}

namespace view::widgets {

class TabBar : public BaseWidgets {
public:
    TabBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;
    // Sets the colours for the current theme and marks the page that is open.
    void apply_theme();

private:
    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    std::array<lv_obj_t*, 5> tabs_{};
    std::array<lv_obj_t*, 5> ticks_{};
};

} // namespace view::widgets
