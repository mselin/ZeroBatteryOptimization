/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "base_widget.h"
#include "lvgl.h"

#include <functional>
#include <string>

namespace app {
class AssetManager;
}

namespace viewmodel {
class BaseViewModel;
}

namespace view::widgets {

// Modal "ENTER confirm / ESC cancel" box. The owner routes the two keys.
class ConfirmDialog : public BaseWidgets {
public:
    ConfirmDialog(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;
    void show(const std::string& title, const std::string& body, std::function<void()> on_confirm);
    void accept();
    void hide();
    bool visible() const;

private:
    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* body_{nullptr};
    lv_obj_t* footer_{nullptr};
    std::function<void()> on_confirm_;
};

} // namespace view::widgets
