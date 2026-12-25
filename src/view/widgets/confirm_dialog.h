/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The box that asks before something is done: a title, a few lines of text
 * and "ENTER Confirm / ESC Cancel", over the dimmed page.
 *
 * The key controller (app.cpp) owns the one dialog and puts it on LVGL's top
 * layer, so it covers whichever page is open. The power view model reaches it
 * through its confirm hook. The dialog reads no keys itself: while it is
 * visible the controller sends ENTER to accept() and ESC to hide(), and lets
 * no key through to the page below.
 *
 * The action is kept only while the dialog is open, and runs at most once.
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

class ConfirmDialog : public BaseWidgets {
public:
    ConfirmDialog(lv_obj_t* parent, viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

    void build() override;

    // Opens the dialog in the colours of the current theme. They are set here
    // and not bound to the theme: it cannot change while the dialog is open,
    // because the dialog takes every key.
    void show(const std::string& title, const std::string& body, std::function<void()> on_confirm);
    // ENTER: closes the dialog, then runs the action. In that order, so that
    // the action may open the dialog again.
    void accept();
    // ESC: closes the dialog and forgets the action.
    void hide();
    bool visible() const;

private:
    viewmodel::BaseViewModel& view_model_;
    app::AssetManager& assets_;
    // core_obj_ is the dimmed layer over the whole screen, with the panel on it.
    lv_obj_t* panel_{nullptr};
    lv_obj_t* title_{nullptr};
    lv_obj_t* body_{nullptr};
    lv_obj_t* footer_{nullptr};
    std::function<void()> on_confirm_;
};

} // namespace view::widgets
