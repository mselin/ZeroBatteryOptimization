/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The Tweaks page: every tweak in the model's item table, one row each.
 *
 * A row has a box that is filled while the tweak is on, the tweak's name, and
 * its state as the helper reported it. "ON" in capitals was switched on by this
 * app and can be undone; "on" was so already. A "+" in front marks the row for
 * the keys that work on several rows.
 *
 * ENTER switches the row under the cursor now. SPACE marks it. A applies and U
 * undoes the marked rows, or the cursor's row when none is marked. S goes to
 * the Sets page to save the marks as a set, and N clears them. On the governor
 * row, Z and C pick the governor.
 *
 * Applying asks first when a tweak can cut connectivity or a peripheral, and
 * always while tweaks are kept after a restart. Six rows fit on the page, so
 * the list scrolls with the cursor, and a thin bar on the right edge shows
 * where it stands.
 */

#pragma once

#include "base_screen.h"

#include <array>

namespace screen {

class TweaksScreen final : public BaseScreen {
public:
    TweaksScreen(viewmodel::BaseViewModel& view_model,
                 viewmodel::PowerViewModel& power,
                 app::AssetManager& assets);

    bool on_key(uint32_t key) override;

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    static constexpr int kVisibleRows = 6;
    static constexpr int kRowHeight = 18;

    struct Row {
        lv_obj_t* box{nullptr};
        lv_obj_t* tick{nullptr}; // fill of the state box
        lv_obj_t* mark{nullptr};
        lv_obj_t* name{nullptr};
        lv_obj_t* state{nullptr};
        lv_obj_t* background{nullptr};
    };

    // What the keys do, in the order tweaks_screen.cpp defines them.
    void move_cursor(int delta);
    // The marked rows, or the cursor's row when none is marked.
    model::ItemMask selection_or_cursor();
    // Checks, asks when that is called for, and then applies.
    void apply_mask(model::ItemMask mask);
    // ENTER: undoes a tweak this app switched on, applies one that is off.
    void toggle_now(std::size_t index);

    std::array<Row, kVisibleRows> rows_{};
    lv_obj_t* scroll_mark_{nullptr};
    lv_obj_t* hint_{nullptr};
    // Index of the item in the top row.
    int first_visible_{0};
};

} // namespace screen
