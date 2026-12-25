/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "power_model.h"

#include "atomic_file.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

namespace model {
namespace {

// Order matches ITEMS in helper/zbo-helper.
constexpr std::array<ItemInfo, kItemCount> kItems = {{
    {"wifi_ps", "Wi-Fi power save", "Let the Wi-Fi chip sleep between beacons", false},
    {"bt", "Bluetooth off", "Stop and disable bluetooth.service", false},
    {"journal", "Journal in RAM", "Keep the system log off the SD card", false},
    {"services", "Background services", "Disable cloud-init, avahi, cups, apt timers...", false},
    {"governor", "CPU governor", "Use a power-saving frequency governor", false},
    {"leds", "Board LEDs off", "Turn the status LEDs off", false},
    {"gpu", "GPU memory 64M", "Smaller GPU split in config.txt (needs reboot)", false},
    {"ext_5v", "Ext 5V rail off", "Cut power to the external 5 V output", true},
    {"grove_5v", "Grove 5V off", "Cut power to the Grove port", true},
    {"desktop", "Desktop off", "Disable the lightdm display manager", true},
    {"media", "Automount off", "Stop the udisks2 storage daemon", false},
    {"wifi_radio", "Wi-Fi radio off", "Turn Wi-Fi off completely (drops SSH!)", true},
    {"eth_sleep", "Ethernet sleep", "Let the USB Ethernet chip sleep when unused", false},
}};

} // namespace

const std::array<ItemInfo, kItemCount>& item_table() {
    return kItems;
}

int item_index(std::string_view id) {
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        if (id == kItems[i].id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::string mask_to_csv(ItemMask mask) {
    std::string csv;
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        if ((mask >> i) & 1U) {
            if (!csv.empty()) {
                csv += ',';
            }
            csv += kItems[i].id;
        }
    }
    return csv.empty() ? "none" : csv;
}

namespace {

// Cuts `text` at every `separator`. There is always at least one part, and
// the parts point into `text`.
std::vector<std::string_view> split(std::string_view text, char separator) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (true) {
        const auto end = text.find(separator, start);
        if (end == std::string_view::npos) {
            parts.push_back(text.substr(start));
            return parts;
        }
        parts.push_back(text.substr(start, end - start));
        start = end + 1;
    }
}

} // namespace

ItemMask csv_to_mask(std::string_view csv) {
    ItemMask mask = 0;
    for (const auto part : split(csv, ',')) {
        const int index = item_index(part);
        if (index >= 0) {
            mask |= 1U << index;
        }
    }
    return mask;
}

std::string mask_to_labels(ItemMask mask, std::string_view separator) {
    std::string labels;
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        if ((mask >> i) & 1U) {
            if (!labels.empty()) {
                labels += separator;
            }
            labels += kItems[i].label;
        }
    }
    return labels;
}

int mask_count(ItemMask mask) {
    int count = 0;
    for (mask &= kAllItems; mask; mask >>= 1U) {
        count += static_cast<int>(mask & 1U);
    }
    return count;
}

namespace {

// The built-in sets. Each holds the one before it, and none switches the
// Wi-Fi radio off: that cuts the connection the user may be working over, so
// it is only ever the user's own choice.
constexpr ItemMask bit(std::string_view id) {
    for (std::size_t i = 0; i < kItems.size(); ++i) {
        if (id == kItems[i].id) {
            return 1U << i;
        }
    }
    return 0;
}

constexpr ItemMask kLightSet = bit("wifi_ps") | bit("governor") | bit("leds");
constexpr ItemMask kBalancedSet =
    kLightSet | bit("bt") | bit("journal") | bit("services") | bit("media") | bit("eth_sleep");
constexpr ItemMask kMaxSet = kAllItems & ~bit("wifi_radio");

} // namespace

PowerModel::PowerModel()
    : sets_{{
          {"Light", '1', false, kLightSet},
          {"Balanced", '2', false, kBalancedSet},
          {"Max battery", '3', false, kMaxSet},
          {"Custom A", '9', true, 0},
          {"Custom B", '0', true, 0},
      }} {
}

namespace {

// What one status text says. It is gathered line by line and taken over by
// the model only when the text turns out to be a status, so a refresh that
// failed (sudo asking for a password, a helper that stopped half way) keeps
// the last good state on the screen.
struct StatusDraft {
    std::array<ItemStatus, kItemCount> items{};
    std::string version;
    std::string governor_target;
    std::vector<std::string> governors;
    int backlight_percent = -1;
    // An older helper has no such line: treat that as "not available".
    Autostart autostart = Autostart::Unavailable;
    int items_seen = 0;
};

using Fields = std::vector<std::string_view>;

// item|<id>|on, off or na|<managed: 1 or 0>|<detail>
// An item this build does not know is skipped and does not count.
void read_item(const Fields& fields, StatusDraft& draft) {
    const int index = fields.size() >= 5 ? item_index(fields[1]) : -1;
    if (index < 0) {
        return;
    }
    auto& item = draft.items[static_cast<std::size_t>(index)];
    item.state = fields[2] == "on"    ? ItemState::On
                 : fields[2] == "off" ? ItemState::Off
                                      : ItemState::Unavailable;
    item.managed = fields[3] == "1";
    item.detail = std::string(fields[4]);
    ++draft.items_seen;
}

// governors|<stored choice>|<name>,<name>,...
void read_governors(const Fields& fields, StatusDraft& draft) {
    if (fields.size() < 3) {
        return;
    }
    draft.governor_target = std::string(fields[1]);
    for (const auto name : split(fields[2], ',')) {
        if (!name.empty()) {
            draft.governors.emplace_back(name);
        }
    }
}

// backlight|<percent>
// Anything but a whole number from 0 to 100 is not taken.
void read_backlight(const Fields& fields, StatusDraft& draft) {
    if (fields[1].empty()) {
        return;
    }
    const std::string value(fields[1]);
    char* end = nullptr;
    const long parsed = std::strtol(value.c_str(), &end, 10);
    if (end && *end == '\0' && parsed >= 0 && parsed <= 100) {
        draft.backlight_percent = static_cast<int>(parsed);
    }
}

// autostart|on or off
// Any other word (a unit that is masked or missing) means it cannot be used.
void read_autostart(const Fields& fields, StatusDraft& draft) {
    draft.autostart = fields[1] == "on"    ? Autostart::On
                      : fields[1] == "off" ? Autostart::Off
                                           : Autostart::Unavailable;
}

// zbo|<version>
void read_version(const Fields& fields, StatusDraft& draft) {
    draft.version = std::string(fields[1]);
}

// The kinds of line a status has, each with the function that reads it.
using LineReader = void (*)(const Fields&, StatusDraft&);
constexpr std::array<std::pair<std::string_view, LineReader>, 5> kLineReaders = {{
    {"zbo", read_version},
    {"item", read_item},
    {"governors", read_governors},
    {"backlight", read_backlight},
    {"autostart", read_autostart},
}};

// A status line is a kind and its values, separated by '|'. Every kind has at
// least one value, and a line of a kind this build does not know is skipped.
void read_status_line(std::string_view line, StatusDraft& draft) {
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    const Fields fields = split(line, '|');
    if (fields.size() < 2) {
        return;
    }
    for (const auto& [kind, read] : kLineReaders) {
        if (fields[0] == kind) {
            read(fields, draft);
            return;
        }
    }
}

} // namespace

bool PowerModel::parse_status(std::string_view text) {
    StatusDraft draft;
    for (const auto line : split(text, '\n')) {
        read_status_line(line, draft);
    }
    if (draft.version.empty() || draft.items_seen == 0) {
        return false;
    }
    items_ = std::move(draft.items);
    helper_version_ = std::move(draft.version);
    governor_target_ = std::move(draft.governor_target);
    governors_ = std::move(draft.governors);
    backlight_percent_ = draft.backlight_percent;
    autostart_ = draft.autostart;
    status_valid_ = true;
    return true;
}

ItemMask PowerModel::managed_mask() const {
    ItemMask mask = 0;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        mask |= items_[i].managed ? (1U << i) : 0U;
    }
    return mask;
}

ItemMask PowerModel::on_mask() const {
    ItemMask mask = 0;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        mask |= items_[i].state == ItemState::On ? (1U << i) : 0U;
    }
    return mask;
}

ItemMask PowerModel::available_mask() const {
    ItemMask mask = 0;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        mask |= items_[i].state != ItemState::Unavailable ? (1U << i) : 0U;
    }
    return mask;
}

std::string PowerModel::cycle_governor(std::string_view current, int direction) const {
    if (governors_.empty()) {
        return {};
    }
    const auto count = static_cast<int>(governors_.size());
    int index = 0;
    for (int i = 0; i < count; ++i) {
        if (governors_[static_cast<std::size_t>(i)] == current) {
            index = i + (direction < 0 ? -1 : 1);
            break;
        }
    }
    index = ((index % count) + count) % count;
    return governors_[static_cast<std::size_t>(index)];
}

void PowerModel::toggle_selected(std::size_t index) {
    if (index < kItemCount) {
        selection_ ^= 1U << index;
    }
}

void PowerModel::set_custom(std::size_t index, ItemMask mask) {
    if (index < kSetCount && sets_[index].custom) {
        sets_[index].items = mask & kAllItems;
    }
}

int PowerModel::set_for_key(char key) const {
    for (std::size_t i = 0; i < sets_.size(); ++i) {
        if (sets_[i].key == key) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int PowerModel::active_set() const {
    if (!status_valid_) {
        return -1;
    }
    const ItemMask available = available_mask();
    const ItemMask managed = managed_mask();
    if (managed == 0) {
        return -1;
    }
    for (std::size_t i = 0; i < sets_.size(); ++i) {
        if (sets_[i].items != 0 && (sets_[i].items & available) == managed) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// File format, one line per custom slot:  custom<N>=item,item,...
bool PowerModel::load_sets(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        return false;
    }
    std::string line;
    int lines = 0;
    while (std::getline(file, line) && ++lines <= 64) {
        const auto equals = line.find('=');
        if (line.size() > 512 || equals == std::string::npos || line.rfind("custom", 0) != 0) {
            continue;
        }
        const std::string slot = line.substr(6, equals - 6);
        if (slot.size() != 1 || slot[0] < '0' || slot[0] > '9') {
            continue;
        }
        const std::size_t index = kFirstCustomSet + static_cast<std::size_t>(slot[0] - '0');
        if (index < kSetCount) {
            set_custom(index, csv_to_mask(std::string_view(line).substr(equals + 1)));
        }
    }
    return true;
}

bool PowerModel::save_sets(const std::string& path) const {
    std::ostringstream text;
    text << "# Zero Battery Opt custom sets\n";
    for (std::size_t i = kFirstCustomSet; i < kSetCount; ++i) {
        text << "custom" << (i - kFirstCustomSet) << '='
             << (sets_[i].items ? mask_to_csv(sets_[i].items) : std::string()) << '\n';
    }
    return write_file_atomic(path, text.str());
}

} // namespace model
