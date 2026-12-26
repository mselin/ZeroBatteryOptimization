/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "sets_screen.h"

#include <algorithm>
#include <string>

namespace screen {
namespace {

// The list takes this much of the width, in pixels; the panel has the rest.
constexpr int kListWidth = 150;
// The two rows below the sets.
constexpr int kRestoreRow = static_cast<int>(model::kSetCount);
constexpr int kBootRow = kRestoreRow + 1;

} // namespace

SetsScreen::SetsScreen(viewmodel::BaseViewModel& view_model,
                       viewmodel::PowerViewModel& power,
                       app::AssetManager& assets)
    : BaseScreen(view_model, power, assets) {
    init();
}

namespace {

// One line for the confirmation dialogs, so nobody is surprised after a reboot.
const char* boot_note(const model::PowerModel& model) {
    return model.autostart() == model::Autostart::On ? "\nKept after restart (B changes this)."
                                                     : "\nLasts until restart (B changes this).";
}

} // namespace

void SetsScreen::request_set(viewmodel::PowerViewModel& power, std::size_t index) {
    if (power.changing(model::kAllItems)) {
        power.notify_busy();
        return;
    }
    auto& model = power.model();
    const auto& set = model.set(index);
    if (!model.status_valid()) {
        power.notify("Helper status not available yet", viewmodel::NoticeTone::Warning);
        return;
    }
    if (set.items == 0) {
        power.notify(std::string(set.name) + " is empty: mark tweaks, then S on Sets",
                     viewmodel::NoticeTone::Warning);
        return;
    }
    const model::ItemMask wanted = set.items & model.available_mask();
    if (wanted == 0) {
        power.notify("Nothing in this set is available on this device", viewmodel::NoticeTone::Warning);
        return;
    }
    const model::ItemMask dropped = model.managed_mask() & ~wanted;
    std::string body = "Apply: " + model::mask_to_labels(wanted);
    if (dropped) {
        body += "\nUndo: " + model::mask_to_labels(dropped);
    }
    body += boot_note(model);
    power.confirm(true, std::string("Use set \"") + set.name + "\"?", body,
                  [&power, index] { power.apply_set(index); });
}

void SetsScreen::request_restore(viewmodel::PowerViewModel& power) {
    if (power.changing(model::kAllItems) || power.changing_autostart()) {
        power.notify_busy();
        return;
    }
    const model::ItemMask managed = power.model().managed_mask();
    std::string body = managed ? "Undo: " + model::mask_to_labels(managed)
                               : std::string("No tweaks are applied; this only resets the backlight.");
    if (power.model().autostart() == model::Autostart::On) {
        body += "\nAlso stops keeping tweaks after restart.";
    }
    power.confirm(true, "Restore all original settings?", body, [&power] { power.restore_all(); });
}

void SetsScreen::request_autostart(viewmodel::PowerViewModel& power) {
    if (power.changing_autostart()) {
        power.notify_busy();
        return;
    }
    switch (power.model().autostart()) {
    case model::Autostart::On:
        // Back to the default needs no question.
        power.set_autostart(false);
        return;
    case model::Autostart::Off:
        power.confirm(true,
                      "Keep tweaks after restart?",
                      "Applied tweaks are saved and run again at every boot. "
                      "A bad tweak then survives a reboot.\nSwitch off: B again, or R (restore).",
                      [&power] { power.set_autostart(true); });
        return;
    case model::Autostart::Unavailable:
    default:
        power.notify(power.model().status_valid() ? "Boot unit not available on this system"
                                                  : "Helper status not available yet",
                     viewmodel::NoticeTone::Warning);
        return;
    }
}

void SetsScreen::build_content(lv_obj_t* content) {
    for (int i = 0; i < kRows; ++i) {
        auto& row = rows_[static_cast<std::size_t>(i)];
        row.background = lv_obj_create(content);
        lv_obj_remove_style_all(row.background);
        lv_obj_set_size(row.background, kListWidth, kRowHeight);
        lv_obj_set_pos(row.background, 2, 1 + i * kRowHeight);
        lv_obj_set_style_radius(row.background, 3, 0);
        lv_obj_set_style_border_width(row.background, 1, 0); // cursor frame, shown in refresh()
        lv_obj_clear_flag(row.background, LV_OBJ_FLAG_SCROLLABLE);
        row.key = make_label(row.background, 12, true, 4, -1, 14);
        row.name = make_label(row.background, 12, false, 21, -1, kListWidth - 24);
    }

    detail_title_ = make_label(content, 12, true, kListWidth + 10, 2, view::kScreenWidth - kListWidth - 16);
    detail_ = lv_label_create(content);
    lv_obj_set_style_text_font(detail_, font(11), 0);
    lv_label_set_long_mode(detail_, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(detail_, kListWidth + 10, 20);
    lv_obj_set_size(detail_, view::kScreenWidth - kListWidth - 16, kRows * kRowHeight - 20);

    hint_ = make_hint(content);
}

// Two parts. First the list: every row again, with the cursor's frame and what
// the row says about its set, about restoring or about the boot option. Then
// the panel and the hint line for the row under the cursor, which is one of
// three kinds: restore, boot, or a set.
void SetsScreen::refresh() {
    const auto palette = colors();
    auto& model = power().model();
    int& cursor = power().sets_cursor;
    cursor = std::clamp(cursor, 0, kRows - 1);
    const int active = model.active_set();

    for (int i = 0; i < kRows; ++i) {
        auto& row = rows_[static_cast<std::size_t>(i)];
        lv_obj_set_style_bg_color(row.background, palette.button, 0);
        lv_obj_set_style_bg_opa(row.background, i == cursor ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_color(row.background, palette.text, 0);
        lv_obj_set_style_border_opa(row.background, i == cursor ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_text_color(row.key, palette.primary, 0);
        if (i == kRestoreRow) {
            lv_label_set_text(row.key, "R");
            lv_label_set_text(row.name, "Restore all");
            lv_obj_set_style_text_color(row.name, palette.warning, 0);
            continue;
        }
        if (i == kBootRow) {
            const auto autostart = model.autostart();
            lv_label_set_text(row.key, "B");
            lv_label_set_text(row.name,
                              autostart == model::Autostart::On    ? "At boot: keep"
                              : autostart == model::Autostart::Off ? "At boot: nothing"
                                                                   : "At boot: n/a");
            lv_obj_set_style_text_color(row.name,
                                        autostart == model::Autostart::On    ? palette.success
                                        : autostart == model::Autostart::Off ? palette.text
                                                                             : palette.text_disabled,
                                        0);
            continue;
        }
        const auto& set = model.set(static_cast<std::size_t>(i));
        const char key_text[2] = {set.key, '\0'};
        lv_label_set_text(row.key, key_text);
        if (i == active) {
            lv_label_set_text_fmt(row.name, "%s  (in use)", set.name);
            lv_obj_set_style_text_color(row.name, palette.success, 0);
        } else if (set.items == 0) {
            lv_label_set_text_fmt(row.name, "%s  (empty)", set.name);
            lv_obj_set_style_text_color(row.name, palette.text_disabled, 0);
        } else {
            lv_label_set_text(row.name, set.name);
            lv_obj_set_style_text_color(row.name, palette.text, 0);
        }
    }

    lv_obj_set_style_text_color(detail_title_, palette.text, 0);
    lv_obj_set_style_text_color(detail_, palette.text, 0);
    lv_obj_set_style_text_color(hint_, palette.text_disabled, 0);
    if (cursor == kRestoreRow) {
        lv_label_set_text(detail_title_, "Undo everything");
        const auto managed = model.managed_mask();
        lv_label_set_text(detail_, managed ? model::mask_to_labels(managed, "\n").c_str()
                                           : "Nothing is applied by this app right now.");
        lv_label_set_text(hint_, "ENTER restore original settings");
        return;
    }
    if (cursor == kBootRow) {
        lv_label_set_text(detail_title_, "After a reboot");
        switch (model.autostart()) {
        case model::Autostart::On:
            lv_label_set_text(detail_,
                              "Tweaks are saved permanently and re-applied at "
                              "every boot.");
            lv_label_set_text(hint_, "ENTER or B  stop keeping (ends at restart)");
            break;
        case model::Autostart::Off:
            lv_label_set_text(detail_,
                              "Nothing runs at boot (default). Every tweak "
                              "ends at the next restart.");
            lv_label_set_text(hint_, "ENTER or B  keep after restart (asks first)");
            break;
        case model::Autostart::Unavailable:
        default:
            lv_label_set_text(detail_,
                              "The boot unit is not installed or is masked, "
                              "so nothing runs at boot.");
            lv_label_set_text(hint_, "Not available on this system");
            break;
        }
        return;
    }

    const auto& set = model.set(static_cast<std::size_t>(cursor));
    lv_label_set_text_fmt(detail_title_, "%s: %d tweak(s)", set.name, model::mask_count(set.items));
    if (set.items == 0) {
        lv_label_set_text(detail_, "Empty slot.\nMark tweaks on Tweaks,\nthen press S here.");
    } else {
        lv_label_set_text(detail_, model::mask_to_labels(set.items, ", ").c_str());
    }
    if (power().busy()) {
        lv_label_set_text(hint_, "Working...");
        lv_obj_set_style_text_color(hint_, palette.warning, 0);
    } else if (set.custom) {
        lv_label_set_text_fmt(hint_,
                              "ENTER apply   L load marks   S save %d marked here",
                              model::mask_count(model.selection()));
    } else {
        lv_label_set_text(hint_, "ENTER apply   L load into marks   (built-in set)");
    }
}

bool SetsScreen::on_key(uint32_t key) {
    auto& model = power().model();
    int& cursor = power().sets_cursor;
    const bool on_set = cursor < kRestoreRow;
    const auto index = static_cast<std::size_t>(cursor);
    switch (key) {
        case LV_KEY_UP:
            cursor = (cursor + kRows - 1) % kRows;
            power().touch();
            return true;
        case LV_KEY_DOWN:
            cursor = (cursor + 1) % kRows;
            power().touch();
            return true;
        case LV_KEY_ENTER:
            if (on_set) {
                request_set(power(), index);
            }
            else if (cursor == kRestoreRow) {
                request_restore(power());
            }
            else {
                request_autostart(power());
            }
            return true;
        case 'b':
            request_autostart(power());
            return true;
        case 'l':
            if (on_set && model.set(index).items) {
                model.set_selection(model.set(index).items);
                power().notify("Loaded into marks: edit here", viewmodel::NoticeTone::Info);
                view_model().show_page(model::AppPage::Tweaks);
            }
            return true;
        case 's':
            if (!on_set || !model.set(index).custom) {
                power().notify("Only Custom A / B can be overwritten", viewmodel::NoticeTone::Warning);
            }
            else if (model.selection() == 0) {
                // Before the question, not after "Overwrite?" was answered.
                power().notify("Mark tweaks on the Tweaks page first", viewmodel::NoticeTone::Warning);
            }
            else {
                power().confirm(model.set(index).items != 0,
                                std::string("Overwrite ") + model.set(index).name + "?",
                                "New content: " + model::mask_to_labels(model.selection()),
                                [&vm = power(), index] { vm.save_selection_to(index); });
            }
            return true;
        default:
            return false;
    }
}

} // namespace screen
