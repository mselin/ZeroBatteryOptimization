/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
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

// Bottom strip showing the four pages and their number keys.
class TabBar : public BaseWidgets {
public:
    TabBar(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;
    void apply_theme();

private:
    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    std::array<lv_obj_t*, 4> tabs_{};
};

} // namespace view::widgets
