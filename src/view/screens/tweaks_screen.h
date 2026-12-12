/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "base_screen.h"

#include <array>

namespace screen {

// One row per optimisation: a box showing the live state, a "+" mark for batch actions.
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

    void move_cursor(int delta);
    void toggle_now(std::size_t index);
    void apply_mask(model::ItemMask mask);
    model::ItemMask selection_or_cursor();

    std::array<Row, kVisibleRows> rows_{};
    lv_obj_t* scroll_mark_{nullptr};
    lv_obj_t* hint_{nullptr};
    int first_visible_{0};
};

} // namespace screen
