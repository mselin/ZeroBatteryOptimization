/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The Status page, which the app opens on and ESC comes back to: what the
 * battery current is right now, and the state that it depends on.
 *
 * Down the left are the battery current, the charge and voltage, the estimated
 * runtime, the SoC temperature with the governor, the backlight level and a
 * summary of the tweaks. On the right is a chart of the current over the last
 * 60 seconds. The hint line at the bottom becomes a warning while the USB hub
 * seems to be switched on.
 *
 * Z and C change the backlight in steps of 10 percent, and ENTER asks the
 * helper for the status again. The page measures nothing itself: every value
 * comes from the power view model.
 */

#pragma once

#include "base_screen.h"

namespace screen {

class DashboardScreen final : public BaseScreen {
public:
    DashboardScreen(viewmodel::BaseViewModel& view_model,
                    viewmodel::PowerViewModel& power,
                    app::AssetManager& assets);

    bool on_key(uint32_t key) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    // The lines of text from top to bottom, then the chart with its caption.
    lv_obj_t* current_{nullptr};
    lv_obj_t* battery_{nullptr};
    lv_obj_t* runtime_{nullptr};
    lv_obj_t* system_{nullptr};
    lv_obj_t* backlight_{nullptr};
    lv_obj_t* tweaks_{nullptr};
    lv_obj_t* hint_{nullptr};
    lv_obj_t* chart_{nullptr};
    lv_obj_t* chart_caption_{nullptr};
    lv_chart_series_t* series_{nullptr};
};

} // namespace screen
