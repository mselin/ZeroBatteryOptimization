/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "base_screen.h"

#include <array>

namespace screen {

// Built-in and user-defined optimisation sets, plus "restore all".
class SetsScreen final : public BaseScreen {
public:
    SetsScreen(viewmodel::BaseViewModel& view_model,
               viewmodel::PowerViewModel& power,
               app::AssetManager& assets);

    bool on_key(uint32_t key) override;

    // Shared with the global quick keys.
    static void request_set(viewmodel::PowerViewModel& power, std::size_t index);
    static void request_restore(viewmodel::PowerViewModel& power);
    // Switches "re-apply at boot" on (after a confirmation) or off.
    static void request_autostart(viewmodel::PowerViewModel& power);

protected:
    void build_content(lv_obj_t* content) override;
    void refresh() override;

private:
    static constexpr int kRows = static_cast<int>(model::kSetCount) + 2; // + restore, at boot
    static constexpr int kRowHeight = 15;

    struct Row {
        lv_obj_t* background{nullptr};
        lv_obj_t* key{nullptr};
        lv_obj_t* name{nullptr};
    };

    std::array<Row, kRows> rows_{};
    lv_obj_t* detail_title_{nullptr};
    lv_obj_t* detail_{nullptr};
    lv_obj_t* hint_{nullptr};
};

} // namespace screen
