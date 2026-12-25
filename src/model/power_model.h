/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The state of the power tweaks, as the screens need it: the fixed list of
 * tweaks ("items"), what the root helper last reported about each, which rows
 * the user ticked, and the optimisation sets.
 *
 * The power view model owns one PowerModel. It hands it the text that
 * `zbo-helper status` printed and reads the answers back for the screens.
 * The model changes nothing on the device: it only says what the helper
 * should be asked for, as a list of item names.
 *
 * A group of items is an ItemMask, one bit per item in the order of the item
 * table. The table has the same order as ITEMS in helper/zbo-helper, and the
 * names in it are the only item names that ever reach the helper.
 *
 * Plain C++: no LVGL, and no I/O besides the small file of custom sets, so it
 * is unit-tested on any host (tests/test_power_model.cpp).
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace model {

// The items are fixed at build time: one row on the Tweaks page each.
struct ItemInfo {
    const char* id;    // identifier understood by zbo-helper
    const char* label; // short row label
    const char* note;  // one-line explanation
    bool disruptive;   // ask before applying (can cut connectivity or peripherals)
};

constexpr std::size_t kItemCount = 13;

const std::array<ItemInfo, kItemCount>& item_table();
// Position of `id` in the table, or -1 for a name that is not an item.
int item_index(std::string_view id);

// A group of items travels as a mask inside the app, as comma-separated
// names on the helper's command line and in the sets file, and as labels in
// front of people.
using ItemMask = std::uint32_t;
constexpr ItemMask kAllItems = (1U << kItemCount) - 1U;

// "wifi_ps,bt" for the helper command line; "none" for an empty mask.
std::string mask_to_csv(ItemMask mask);
// The way back. A name that is not an item is left out, so nothing but item
// names comes out of a mask again.
ItemMask csv_to_mask(std::string_view csv);
// "Wi-Fi power save, Bluetooth off" for people.
std::string mask_to_labels(ItemMask mask, std::string_view separator = ", ");
int mask_count(ItemMask mask);

// What the helper reports about one item. Unavailable means this device or
// this system does not have what the tweak changes.
enum class ItemState { Off, On, Unavailable };

struct ItemStatus {
    ItemState state{ItemState::Unavailable};
    bool managed{false}; // changed by this app, so it can be undone
    std::string detail;
};

// Whether tweaks are kept (stored permanently, re-applied at boot).
// Off is the default; only the user can switch it on.
enum class Autostart { Unavailable, Off, On };

// An optimisation set is a named group of items that is applied with one key.
// Three are built in; two slots are the user's.
struct OptSet {
    const char* name;
    char key;       // quick-access key
    bool custom;    // user-defined slot
    ItemMask items; // 0 on a custom slot means "empty"
};

constexpr std::size_t kSetCount = 5;
constexpr std::size_t kFirstCustomSet = 3;

class PowerModel {
public:
    PowerModel();

    // The helper's status. Until the first good one arrives, every item is
    // Unavailable and status_valid() is false.
    //
    // Parses `zbo-helper status` output. Returns false (and keeps the previous
    // state) unless the text carries the version line and at least one item.
    bool parse_status(std::string_view text);
    bool status_valid() const { return status_valid_; }
    const std::string& helper_version() const { return helper_version_; }
    const ItemStatus& item(std::size_t index) const { return items_[index]; }
    ItemMask managed_mask() const;
    ItemMask on_mask() const;
    ItemMask available_mask() const;
    Autostart autostart() const {
        return autostart_;
    }

    // The governor the "CPU governor" row applies. It is the helper's stored
    // choice, not what the kernel runs now: the two differ while the row is off.
    const std::string& governor_target() const { return governor_target_; }
    // Shown at once when the user picks another; the next status confirms it.
    void set_governor_target(std::string name) {
        governor_target_ = std::move(name);
    }
    const std::vector<std::string>& governors() const { return governors_; }
    // Next governor in the available list, starting from `current`.
    std::string cycle_governor(std::string_view current, int direction) const;

    // Display backlight in percent, 0 to 100; -1 when the helper gave none.
    int backlight_percent() const { return backlight_percent_; }
    void set_backlight_percent(int percent) {
        backlight_percent_ = percent;
    }

    // The rows the user ticked on the Tweaks page. The selection is the
    // user's and stays as it is when a status arrives.
    ItemMask selection() const { return selection_; }
    void set_selection(ItemMask mask) { selection_ = mask & kAllItems; }
    void toggle_selected(std::size_t index);
    bool selected(std::size_t index) const { return (selection_ >> index) & 1U; }

    // The optimisation sets. Only a custom slot can be changed, and the
    // custom slots are all that the sets file holds.
    const OptSet& set(std::size_t index) const { return sets_[index]; }
    void set_custom(std::size_t index, ItemMask mask);
    // Index of the set with this quick-access key, or -1.
    int set_for_key(char key) const;
    // Index of the set whose (available) items are exactly the managed ones.
    int active_set() const;
    // False when the file cannot be opened; the slots then stay as they were.
    bool load_sets(const std::string& path);
    bool save_sets(const std::string& path) const;

private:
    std::array<ItemStatus, kItemCount> items_{};
    std::array<OptSet, kSetCount> sets_;
    std::string helper_version_;
    std::string governor_target_;
    std::vector<std::string> governors_;
    int backlight_percent_{-1};
    Autostart autostart_{Autostart::Unavailable};
    ItemMask selection_{0};
    bool status_valid_{false};
};

} // namespace model
