/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "base_screen.h"

namespace screen {

// Before/after comparison: averages battery current over a fixed window.
class MeasureScreen final : public BaseScreen {
public:
    MeasureScreen(viewmodel::BaseViewModel& view_model,
                  viewmodel::PowerViewModel& power,
                  app::AssetManager& assets);

    bool on_key(uint32_t key) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    lv_obj_t* title_{nullptr};
    lv_obj_t* status_{nullptr};
    lv_obj_t* bar_{nullptr};
    lv_obj_t* previous_{nullptr};
    lv_obj_t* latest_{nullptr};
    lv_obj_t* delta_{nullptr};
    lv_obj_t* hint_{nullptr};
};

} // namespace screen
