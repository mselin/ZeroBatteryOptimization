/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "measure_screen.h"

#include <cmath>

namespace screen {

MeasureScreen::MeasureScreen(viewmodel::BaseViewModel& view_model,
                             viewmodel::PowerViewModel& power,
                             app::AssetManager& assets)
    : BaseScreen(view_model, power, assets) {
    init();
}

void MeasureScreen::build_content(lv_obj_t* content) {
    title_ = make_label(content, 13, true, 8, 3, 304);
    status_ = make_label(content, 12, false, 8, 22, 304);

    bar_ = lv_bar_create(content);
    lv_obj_set_size(bar_, 304, 6);
    lv_obj_set_pos(bar_, 8, 42);
    lv_bar_set_range(bar_, 0, viewmodel::PowerViewModel::kMeasureSeconds);

    previous_ = make_label(content, 12, false, 8, 56, 304);
    latest_ = make_label(content, 12, false, 8, 72, 304);
    delta_ = make_label(content, 13, true, 8, 89, 304);
    hint_ = make_hint(content);
}

void MeasureScreen::refresh() {
    const auto palette = colors();
    const auto& averager = power().averager();
    const auto& sample = power().sample();

    for (auto* label : {title_, status_, previous_, latest_, delta_}) {
        lv_obj_set_style_text_color(label, palette.text, 0);
    }
    lv_obj_set_style_text_color(hint_, palette.text_disabled, 0);
    lv_obj_set_style_bg_color(bar_, palette.border, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_, palette.primary, LV_PART_INDICATOR);

    lv_label_set_text_fmt(title_, "Average battery current over %d s",
                          viewmodel::PowerViewModel::kMeasureSeconds);
    if (averager.running()) {
        lv_label_set_text_fmt(status_, "Measuring... %d / %d s   now %d mA", averager.samples_taken(),
                              averager.samples_wanted(),
                              static_cast<int>(std::lround(sample.current_ma)));
        lv_bar_set_value(bar_, averager.samples_taken(), LV_ANIM_OFF);
    } else if (!sample.has_current) {
        lv_label_set_text(status_, "No battery current reading on this device");
        lv_bar_set_value(bar_, 0, LV_ANIM_OFF);
    } else {
        lv_label_set_text_fmt(status_,
                              "Idle. Now %d mA%s",
                              static_cast<int>(std::lround(sample.current_ma)),
                              sample.external_power ? " (unplug USB to measure)" : "");
        lv_bar_set_value(bar_, averager.has_latest() ? averager.samples_wanted() : 0, LV_ANIM_OFF);
    }

    if (averager.has_previous()) {
        lv_label_set_text_fmt(previous_, "Previous run:  %d mA",
                              static_cast<int>(std::lround(averager.previous())));
    } else {
        lv_label_set_text(previous_, "Previous run:  --");
    }
    if (averager.has_latest()) {
        lv_label_set_text_fmt(latest_, "Latest run:    %d mA",
                              static_cast<int>(std::lround(averager.latest())));
    } else {
        lv_label_set_text(latest_, "Latest run:    --");
    }

    if (averager.has_previous() && averager.has_latest() && averager.previous() > 0.5) {
        const double delta = averager.latest() - averager.previous();
        const int tenths = static_cast<int>(std::lround(std::fabs(delta) * 1000.0 / averager.previous()));
        lv_label_set_text_fmt(delta_, "Change: %s%d mA  (%s%d.%d%%)", delta > 0 ? "+" : "",
                              static_cast<int>(std::lround(delta)), delta > 0 ? "+" : "-",
                              tenths / 10, tenths % 10);
        lv_obj_set_style_text_color(delta_, delta <= 0 ? palette.success : palette.warning, 0);
    } else {
        lv_label_set_text(delta_, "Run once before and once after a change");
        lv_obj_set_style_text_color(delta_, palette.text_disabled, 0);
    }

    lv_label_set_text(hint_, averager.running() ? "ENTER stop" : "ENTER start   N clear results");
}

bool MeasureScreen::on_key(uint32_t key) {
    switch (key) {
        case LV_KEY_ENTER:
            power().toggle_measurement();
            return true;
        case 'n':
            // Not during a run: the hint then offers only ENTER, and a slip
            // would throw away both stored results.
            if (power().averager().running()) {
                return true;
            }
            power().averager().clear();
            power().touch();
            return true;
        default:
            return false;
    }
}

} // namespace screen
