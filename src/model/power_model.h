/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Plain C++ state for the power tweaks: what the root helper reports, which
 * rows the user ticked, and the optimisation sets. No LVGL, no I/O besides the
 * small sets file, so it can be unit-tested on any host.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace model {

enum class ItemState { Off, On, Unavailable };

// Whether the boot unit re-applies the runtime tweaks after a reboot.
// Off is the default; only the user can switch it on.
enum class Autostart { Unavailable, Off, On };

struct ItemInfo {
    const char* id;    // identifier understood by zbo-helper
    const char* label; // short row label
    const char* note;  // one-line explanation
    bool disruptive;   // ask before applying (can cut connectivity or peripherals)
};

struct ItemStatus {
    ItemState state{ItemState::Unavailable};
    bool managed{false}; // changed by this app, so it can be undone
    std::string detail;
};

constexpr std::size_t kItemCount = 12;
using ItemMask = std::uint32_t;
constexpr ItemMask kAllItems = (1U << kItemCount) - 1U;

const std::array<ItemInfo, kItemCount>& item_table();
int item_index(std::string_view id);

// "wifi_ps,bt" for the helper command line; "none" for an empty mask.
std::string mask_to_csv(ItemMask mask);
ItemMask csv_to_mask(std::string_view csv);
// "Wi-Fi power save, Bluetooth off" for people.
std::string mask_to_labels(ItemMask mask, std::string_view separator = ", ");
int mask_count(ItemMask mask);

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

    // --- helper status -----------------------------------------------------
    // Parses `zbo-helper status` output. Returns false (and keeps the previous
    // state) unless the text carries the version line and at least one item.
    bool parse_status(std::string_view text);
    bool status_valid() const { return status_valid_; }
    const std::string& helper_version() const { return helper_version_; }
    const ItemStatus& item(std::size_t index) const { return items_[index]; }
    const std::string& governor_target() const { return governor_target_; }
    const std::vector<std::string>& governors() const { return governors_; }
    // Next governor in the available list, starting from `current`.
    std::string cycle_governor(std::string_view current, int direction) const;
    int backlight_percent() const { return backlight_percent_; }
    void set_backlight_percent(int percent) { backlight_percent_ = percent; }
    Autostart autostart() const {
        return autostart_;
    }

    ItemMask managed_mask() const;
    ItemMask on_mask() const;
    ItemMask available_mask() const;

    // --- selection ---------------------------------------------------------
    ItemMask selection() const { return selection_; }
    void set_selection(ItemMask mask) { selection_ = mask & kAllItems; }
    void toggle_selected(std::size_t index);
    bool selected(std::size_t index) const { return (selection_ >> index) & 1U; }

    // --- optimisation sets -------------------------------------------------
    const OptSet& set(std::size_t index) const { return sets_[index]; }
    void set_custom(std::size_t index, ItemMask mask);
    int set_for_key(char key) const;
    // Index of the set whose (available) items are exactly the managed ones.
    int active_set() const;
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

// Averages battery current over a fixed window and keeps the previous result,
// so a tweak can be judged by a before/after pair.
class CurrentAverager {
public:
    void start(int samples_wanted);
    void cancel();
    void clear();
    // Returns true when this sample completed the run.
    bool add(double milliamps);

    bool running() const { return running_; }
    int samples_wanted() const { return wanted_; }
    int samples_taken() const { return taken_; }
    bool has_latest() const { return has_latest_; }
    bool has_previous() const { return has_previous_; }
    double latest() const { return latest_; }
    double previous() const { return previous_; }

private:
    bool running_{false};
    int wanted_{0};
    int taken_{0};
    double sum_{0.0};
    bool has_latest_{false};
    bool has_previous_{false};
    double latest_{0.0};
    double previous_{0.0};
};

} // namespace model
