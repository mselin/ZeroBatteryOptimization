/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The Sets page: apply a whole group of tweaks at once.
 *
 * The list on the left has the built-in sets and the custom slots, each with
 * its quick key, then "Restore all" (R) and "At boot" (B). The panel on the
 * right says what the row under the cursor holds or does. ENTER does what the
 * row says, L loads a set into the marks of the Tweaks page, and S saves the
 * marks into a custom slot, asking first when the slot already holds a set.
 *
 * The quick keys work on every page, so the three request functions are static
 * and the key controller (app.cpp) calls them too. Each one first checks that
 * the change can be made now. It then asks through the confirm dialog before
 * the power view model is told to change anything; only switching "At boot"
 * off, which is the way back to the default, needs no question.
 */

#pragma once

#include "base_screen.h"

#include <array>

namespace screen {

class SetsScreen final : public BaseScreen {
public:
    SetsScreen(viewmodel::BaseViewModel& view_model,
               viewmodel::PowerViewModel& power,
               app::AssetManager& assets);

    bool on_key(uint32_t key) override;

    // Shared with the global quick keys. `index` is the set's place in the
    // model's list of sets.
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

    // One line of the list. The background also carries the cursor's frame.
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
