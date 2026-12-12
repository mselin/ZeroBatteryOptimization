/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "base_model.h"
#include "base_widget.h"
#include "lvgl.h"

namespace app {
class AssetManager;
}

namespace viewmodel {
class BaseViewModel;
}

namespace view::widgets {

// Key reference for the current page.
class HelpPopup : public BaseWidgets {
public:
    HelpPopup(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;
    void show(model::AppPage page);
    void hide();
    bool visible() const;

private:
    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* keys_{nullptr};
    lv_obj_t* actions_{nullptr};
};

} // namespace view::widgets
