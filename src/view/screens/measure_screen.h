/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The Measure page: compare the battery current before and after a change.
 *
 * ENTER starts a run that averages the current over 30 seconds, and stops a
 * run that is going. The page shows how far the run is, the average of the
 * latest run and of the one before it, and the difference between the two in
 * mA and in percent. N clears both results, but not during a run.
 *
 * The averaging itself is the power view model's: it feeds its CurrentAverager
 * (model/measurement.h) one sample a second and refuses to start on USB power,
 * where the gauge shows the charge current. This page starts, stops and shows.
 */

#pragma once

#include "base_screen.h"

namespace screen {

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
    // From top to bottom.
    lv_obj_t* title_{nullptr};
    lv_obj_t* status_{nullptr};
    lv_obj_t* bar_{nullptr};
    lv_obj_t* previous_{nullptr};
    lv_obj_t* latest_{nullptr};
    lv_obj_t* delta_{nullptr};
    lv_obj_t* hint_{nullptr};
};

} // namespace screen
