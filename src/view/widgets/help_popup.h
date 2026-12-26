/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The key reference: a panel over the dimmed page with the keys in one column
 * and what each does in the other. Opened on the Tweaks, Sets or Measure page
 * it lists the keys of that page; on the Status page it lists the keys that
 * work everywhere.
 *
 * The key controller (app.cpp) owns the one popup and puts it on LVGL's top
 * layer. Key 8 or H opens it for the page that is open. While it is visible
 * the controller lets no key through to the page, and 8, H, ESC or ENTER
 * closes it.
 *
 * The texts are in help_popup.cpp. A key that is added or changed is changed
 * there too.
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
    // core_obj_ is the dimmed layer over the whole screen, with the panel on it.
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* keys_{nullptr};
    lv_obj_t* actions_{nullptr};
};

} // namespace view::widgets
