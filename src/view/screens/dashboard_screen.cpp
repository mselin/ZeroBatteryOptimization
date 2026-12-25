/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "dashboard_screen.h"

#include <algorithm>
#include <cmath>

namespace screen {

DashboardScreen::DashboardScreen(viewmodel::BaseViewModel& view_model,
                                 viewmodel::PowerViewModel& power,
                                 app::AssetManager& assets)
    : BaseScreen(view_model, power, assets) {
    init();
}

void DashboardScreen::build_content(lv_obj_t* content) {
    current_ = make_label(content, 20, true, 8, 2, 150);
    battery_ = make_label(content, 12, false, 8, 28, 150);
    runtime_ = make_label(content, 12, false, 8, 44, 150);
    system_ = make_label(content, 12, false, 8, 60, 150);
    backlight_ = make_label(content, 12, false, 8, 76, 150);
    tweaks_ = make_label(content, 12, false, 8, 92, 304);
    hint_ = make_hint(content);

    chart_ = lv_chart_create(content);
    lv_obj_set_size(chart_, 150, 70);
    lv_obj_set_pos(chart_, 164, 4);
    lv_chart_set_type(chart_, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(chart_, viewmodel::PowerViewModel::kHistorySize);
    lv_chart_set_div_line_count(chart_, 3, 0);
    lv_obj_set_style_radius(chart_, 4, 0);
    lv_obj_set_style_border_width(chart_, 1, 0);
    lv_obj_set_style_pad_all(chart_, 3, 0);
    lv_obj_set_style_size(chart_, 0, 0, LV_PART_INDICATOR); // no point markers
    lv_obj_set_style_line_width(chart_, 2, LV_PART_ITEMS);
    series_ = lv_chart_add_series(chart_, lv_color_white(), LV_CHART_AXIS_PRIMARY_Y);

    chart_caption_ = make_label(content, 10, false, 164, 76, 150);
    lv_obj_set_style_text_align(chart_caption_, LV_TEXT_ALIGN_RIGHT, 0);
}

// One pass down the page: each line of text from the latest sample or from the
// model, then the hint line, then the chart. Every branch sets its text, a
// placeholder when the value is not known, so no line keeps an old reading.
//
// The chart's axis does not start at zero. It follows the history in steps of
// 50 mA with room above and below, so that a small change is still seen.
void DashboardScreen::refresh() {
    const auto palette = colors();
    const auto& sample = power().sample();
    auto& model = power().model();

    for (auto* label : {current_, battery_, runtime_, system_, backlight_, tweaks_}) {
        lv_obj_set_style_text_color(label, palette.text, 0);
    }
    lv_obj_set_style_text_color(chart_caption_, palette.text_disabled, 0);

    if (sample.has_current) {
        lv_label_set_text_fmt(current_, "%d mA", static_cast<int>(std::lround(sample.current_ma)));
        lv_obj_set_style_text_color(current_, sample.external_power ? palette.success : palette.text, 0);
    } else {
        lv_label_set_text(current_, "-- mA");
    }

    if (sample.battery_present) {
        const int centivolts = static_cast<int>(std::lround(sample.voltage_v * 100.0));
        lv_label_set_text_fmt(battery_,
                              "%d%%  %d.%02d V  %s",
                              sample.percent,
                              centivolts / 100,
                              centivolts % 100,
                              sample.charging         ? "charging"
                              : sample.external_power ? "plugged in"
                                                      : "on battery");
    } else {
        lv_label_set_text(battery_, "No battery gauge found");
    }

    if (sample.runtime_hours > 0) {
        const int minutes = static_cast<int>(std::lround(sample.runtime_hours * 60.0));
        lv_label_set_text_fmt(runtime_, "Est. runtime %dh %02dm", minutes / 60, minutes % 60);
    } else {
        lv_label_set_text(runtime_, sample.external_power ? "Est. runtime: on USB" : "Est. runtime --");
    }

    const int decidegrees = static_cast<int>(std::lround(sample.temperature_c * 10.0));
    if (sample.has_temperature) {
        lv_label_set_text_fmt(system_, "SoC %d.%d C  %s", decidegrees / 10, decidegrees % 10,
                              sample.governor.empty() ? "" : sample.governor.c_str());
    } else {
        lv_label_set_text_fmt(system_, "Governor %s",
                              sample.governor.empty() ? "--" : sample.governor.c_str());
    }

    if (model.backlight_percent() >= 0) {
        lv_label_set_text_fmt(backlight_, "Backlight %d%%  (Z C)", model.backlight_percent());
    } else {
        lv_label_set_text(backlight_, "Backlight --");
    }

    if (!power().helper_ok()) {
        lv_label_set_text(tweaks_, "Helper not reachable - tweaks unavailable");
        lv_obj_set_style_text_color(tweaks_, palette.error, 0);
    } else if (!model.status_valid()) {
        lv_label_set_text(tweaks_, "Reading tweak status...");
    } else {
        const int active = model.active_set();
        lv_label_set_text_fmt(tweaks_,
                              "Tweaks %d/%d (%d by app, %s)%s%s",
                              model::mask_count(model.on_mask()),
                              static_cast<int>(model::kItemCount),
                              model::mask_count(model.managed_mask()),
                              model.autostart() == model::Autostart::On ? "kept at boot" : "until restart",
                              active >= 0 ? "  " : "",
                              active >= 0 ? model.set(static_cast<std::size_t>(active)).name : "");
    }

    if (power().hub_warning()) {
        lv_label_set_text_fmt(hint_, "USB hub on (%d IRQ/s): switch off, saves ~150 mA",
                              static_cast<int>(power().usb_irq_rate()));
        lv_obj_set_style_text_color(hint_, palette.warning, 0);
    } else {
        lv_label_set_text(hint_, "Z C backlight   1 2 3 sets   R restore   B keep at boot");
        lv_obj_set_style_text_color(hint_, palette.text_disabled, 0);
    }

    // Chart: copy the history and scale the axis to it.
    const auto& history = power().history();
    int32_t* points = lv_chart_get_series_y_array(chart_, series_);
    float low = 1e9F;
    float high = 0.0F;
    for (std::size_t i = 0; i < history.size(); ++i) {
        if (history[i] < 0) {
            points[i] = LV_CHART_POINT_NONE;
            continue;
        }
        points[i] = static_cast<int32_t>(std::lround(history[i]));
        low = std::min(low, history[i]);
        high = std::max(high, history[i]);
    }
    if (high <= 0.0F) {
        low = 0.0F;
        high = 100.0F;
    }
    const int32_t axis_low = std::max(0, static_cast<int32_t>(low / 50.0F) * 50 - 50);
    const int32_t axis_high = (static_cast<int32_t>(high / 50.0F) + 2) * 50;
    lv_chart_set_axis_range(chart_, LV_CHART_AXIS_PRIMARY_Y, axis_low, axis_high);
    lv_chart_set_series_color(chart_, series_, palette.primary);
    lv_obj_set_style_bg_color(chart_, palette.background, 0);
    lv_obj_set_style_border_color(chart_, palette.border, 0);
    lv_obj_set_style_line_color(chart_, palette.border, LV_PART_MAIN);
    lv_chart_refresh(chart_);
    lv_label_set_text_fmt(chart_caption_, "last 60 s, %d-%d mA", static_cast<int>(axis_low),
                          static_cast<int>(axis_high));
}

bool DashboardScreen::on_key(uint32_t key) {
    switch (key) {
        case LV_KEY_LEFT:
            power().adjust_backlight(-10);
            return true;
        case LV_KEY_RIGHT:
            power().adjust_backlight(10);
            return true;
        case LV_KEY_ENTER:
            power().refresh_status();
            return true;
        default:
            return false;
    }
}

} // namespace screen
