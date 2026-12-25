/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "tweaks_screen.h"

#include <algorithm>
#include <string>

namespace screen {
namespace {

// The cursor and the scroll position are ints, so the count is wanted as one.
constexpr int kItemCount = static_cast<int>(model::kItemCount);

} // namespace

TweaksScreen::TweaksScreen(viewmodel::BaseViewModel& view_model,
                           viewmodel::PowerViewModel& power,
                           app::AssetManager& assets)
    : BaseScreen(view_model, power, assets) {
    init();
}

void TweaksScreen::build_content(lv_obj_t* content) {
    for (int i = 0; i < kVisibleRows; ++i) {
        auto& row = rows_[static_cast<std::size_t>(i)];
        row.background = lv_obj_create(content);
        lv_obj_remove_style_all(row.background);
        lv_obj_set_size(row.background, view::kScreenWidth - 8, kRowHeight);
        lv_obj_set_pos(row.background, 2, 1 + i * kRowHeight);
        lv_obj_set_style_radius(row.background, 3, 0);
        lv_obj_set_style_border_width(row.background, 1, 0); // cursor frame, shown in refresh()
        lv_obj_clear_flag(row.background, LV_OBJ_FLAG_SCROLLABLE);

        row.box = lv_obj_create(row.background);
        lv_obj_remove_style_all(row.box);
        lv_obj_set_size(row.box, 12, 12);
        lv_obj_set_pos(row.box, 12, 2);
        lv_obj_set_style_radius(row.box, 2, 0);
        lv_obj_set_style_border_width(row.box, 1, 0);
        lv_obj_clear_flag(row.box, LV_OBJ_FLAG_SCROLLABLE);

        row.tick = lv_obj_create(row.box);
        lv_obj_remove_style_all(row.tick);
        lv_obj_set_size(row.tick, 8, 8);
        lv_obj_center(row.tick);
        lv_obj_set_style_radius(row.tick, 1, 0);
        lv_obj_set_style_bg_opa(row.tick, LV_OPA_COVER, 0);

        row.mark = make_label(row.background, 12, true, 2, 0, 10);
        lv_label_set_text(row.mark, "+");
        row.name = make_label(row.background, 12, false, 29, 0, 126);
        row.state = make_label(row.background, 12, false, 157, 0, 150);
        lv_obj_set_style_text_align(row.state, LV_TEXT_ALIGN_RIGHT, 0);
    }

    scroll_mark_ = lv_obj_create(content);
    lv_obj_remove_style_all(scroll_mark_);
    lv_obj_set_width(scroll_mark_, 2);
    lv_obj_set_style_bg_opa(scroll_mark_, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(scroll_mark_, 1, 0);

    hint_ = make_hint(content);
}

// First the window: the cursor is brought into range, and the visible rows
// move just far enough to hold it. Then every visible row is drawn from the
// item it now stands for, then the scroll marker, then the hint line. The
// hint line goes to what matters most right now: work in progress, the marks,
// the governor keys, or else the note of the cursor's row.
void TweaksScreen::refresh() {
    const auto palette = colors();
    auto& model = power().model();
    const auto& table = model::item_table();

    int& cursor = power().tweaks_cursor;
    cursor = std::clamp(cursor, 0, kItemCount - 1);
    first_visible_ = std::clamp(first_visible_, std::max(0, cursor - kVisibleRows + 1),
                                std::min(cursor, kItemCount - kVisibleRows));

    for (int i = 0; i < kVisibleRows; ++i) {
        const auto index = static_cast<std::size_t>(first_visible_ + i);
        auto& row = rows_[static_cast<std::size_t>(i)];
        const auto& status = model.item(index);
        const bool is_cursor = static_cast<int>(index) == cursor;
        const bool available = model.status_valid() && status.state != model::ItemState::Unavailable;

        lv_obj_set_style_bg_color(row.background, palette.button, 0);
        lv_obj_set_style_bg_opa(row.background, is_cursor ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(row.background, palette.text, 0);
        lv_obj_set_style_border_opa(row.background, is_cursor ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(row.box, available ? palette.text : palette.text_disabled, 0);
        // The box shows the real state (filled = on); "+" marks a row for A / U / S.
        const bool is_on = model.status_valid() && status.state == model::ItemState::On;
        lv_obj_set_style_bg_color(row.tick, status.managed ? palette.success : palette.info, 0);
        lv_obj_set_flag(row.tick, LV_OBJ_FLAG_HIDDEN, !is_on);
        lv_obj_set_style_text_color(row.mark, palette.primary, 0);
        lv_obj_set_flag(row.mark, LV_OBJ_FLAG_HIDDEN, !model.selected(index));

        lv_label_set_text(row.name, table[index].label);
        lv_obj_set_style_text_color(row.name, available ? palette.text : palette.text_disabled, 0);

        std::string text;
        lv_color_t color = palette.text_disabled;
        if (!model.status_valid()) {
            text = "...";
        } else if (status.state == model::ItemState::Unavailable) {
            text = "n/a " + status.detail;
        } else if (status.state == model::ItemState::On) {
            // "ON" was done by this app and can be undone; "on" was already so.
            text = (status.managed ? "ON  " : "on  ") + status.detail;
            color = status.managed ? palette.success : palette.info;
        } else {
            text = "off  " + status.detail;
            // While the governor row is off, Z/C change what applying it would
            // select, not what runs now (that is on the Status page). Show the
            // choice; the empty box already says "off" and both do not fit.
            if (static_cast<int>(index) == model::item_index("governor") &&
                !model.governor_target().empty()) {
                text = "choice: " + model.governor_target();
            }
        }
        lv_label_set_text(row.state, text.c_str());
        lv_obj_set_style_text_color(row.state, color, 0);
    }

    // Thin scroll position marker on the right edge.
    const int track = kVisibleRows * kRowHeight;
    lv_obj_set_height(scroll_mark_, track * kVisibleRows / kItemCount);
    lv_obj_set_pos(scroll_mark_, view::kScreenWidth - 4, 1 + track * first_visible_ / kItemCount);
    lv_obj_set_style_bg_color(scroll_mark_, palette.border, 0);

    const int ticked = model::mask_count(model.selection());
    if (power().busy()) {
        lv_label_set_text(hint_, "Working...");
        lv_obj_set_style_text_color(hint_, palette.warning, 0);
    } else if (ticked > 0) {
        lv_label_set_text_fmt(hint_, "%d marked:  A apply   U undo   S save as set   N clear", ticked);
        lv_obj_set_style_text_color(hint_, palette.primary, 0);
    } else if (cursor == model::item_index("governor")) {
        lv_label_set_text(hint_, "Z C choose governor   SPACE mark   ENTER toggle");
        lv_obj_set_style_text_color(hint_, palette.text_disabled, 0);
    } else {
        // Keys are in the H help; the line is better spent on what the row does.
        lv_label_set_text(hint_, table[static_cast<std::size_t>(cursor)].note);
        lv_obj_set_style_text_color(hint_, palette.text_disabled, 0);
    }
}

void TweaksScreen::move_cursor(int delta) {
    int& cursor = power().tweaks_cursor;
    cursor = (cursor + delta + kItemCount) % kItemCount;
    power().touch();
}

model::ItemMask TweaksScreen::selection_or_cursor() {
    const auto selection = power().model().selection();
    return selection ? selection : (1U << power().tweaks_cursor);
}

namespace {

// The tweaks that can cut connectivity or a peripheral, from the item table.
model::ItemMask disruptive_mask() {
    model::ItemMask mask = 0;
    const auto& table = model::item_table();
    for (std::size_t i = 0; i < table.size(); ++i) {
        mask |= table[i].disruptive ? (1U << i) : 0U;
    }
    return mask;
}

} // namespace

void TweaksScreen::apply_mask(model::ItemMask mask) {
    if (!power().model().status_valid()) {
        // Nothing counts as available until the helper has answered once.
        power().notify("Helper status not available yet", viewmodel::NoticeTone::Warning);
        return;
    }
    mask &= power().model().available_mask();
    if (!mask) {
        power().notify("Not available on this device", viewmodel::NoticeTone::Warning);
        return;
    }
    // Wait while a change to one of these rows is not on screen yet, so nothing
    // is decided (or asked about) from a state that is about to change.
    if (power().changing(mask)) {
        power().notify_busy();
        return;
    }
    const auto risky = mask & disruptive_mask() & ~power().model().on_mask();
    // Kept tweaks come back at every boot, so that always asks first.
    const bool kept = power().model().autostart() == model::Autostart::On;
    std::string body;
    if (risky) {
        body = "This can cut connectivity or peripherals:\n" + model::mask_to_labels(risky) + "\n";
    }
    body += kept ? "Kept after restart (B changes this)." : "Lasts until restart (B changes this).";
    power().confirm(risky != 0 || kept,
                    "Apply " + std::to_string(model::mask_count(mask)) + " tweak(s)?",
                    body,
                    [&vm = power(), mask] { vm.apply(mask); });
}

void TweaksScreen::toggle_now(std::size_t index) {
    const auto& status = power().model().item(index);
    const model::ItemMask mask = 1U << index;
    if (power().changing(mask)) {
        power().notify_busy();
        return;
    }
    if (status.state == model::ItemState::On && status.managed) {
        power().undo(mask);
    } else if (status.state == model::ItemState::On) {
        power().notify("Already on (not changed by this app)", viewmodel::NoticeTone::Info);
    } else {
        apply_mask(mask);
    }
}

bool TweaksScreen::on_key(uint32_t key) {
    auto& model = power().model();
    const auto cursor = static_cast<std::size_t>(power().tweaks_cursor);
    switch (key) {
        case LV_KEY_UP:
            move_cursor(-1);
            return true;
        case LV_KEY_DOWN:
            move_cursor(1);
            return true;
        case kKeySpace:
            model.toggle_selected(cursor);
            power().touch();
            return true;
        case LV_KEY_ENTER:
            toggle_now(cursor);
            return true;
        case 'a':
            apply_mask(selection_or_cursor());
            return true;
        case 'u':
            power().undo(selection_or_cursor());
            return true;
        case 'n':
            model.set_selection(0);
            power().touch();
            return true;
        case 's':
            if (model.selection() == 0) {
                power().notify("Mark rows with SPACE first", viewmodel::NoticeTone::Warning);
            } else {
                power().sets_cursor = static_cast<int>(model::kFirstCustomSet);
                power().notify("Pick a custom slot, then press S", viewmodel::NoticeTone::Info);
                view_model().show_page(model::AppPage::Sets);
            }
            return true;
        case LV_KEY_LEFT:
        case LV_KEY_RIGHT:
            if (static_cast<int>(cursor) == model::item_index("governor")) {
                power().cycle_governor(key == LV_KEY_LEFT ? -1 : 1);
                return true;
            }
            return false;
        default:
            return false;
    }
}

} // namespace screen
