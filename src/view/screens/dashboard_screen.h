/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "base_screen.h"

namespace screen {

// Live battery draw, temperature, governor, backlight and the USB-hub hint.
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
