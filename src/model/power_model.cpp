/*
 * SPDX-FileCopyrightText: 2026 mselin
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "power_model.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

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

PowerModel::PowerModel()
    : sets_{{
          {"Light", '1', false, kLightSet},
          {"Balanced", '2', false, kBalancedSet},
          {"Max battery", '3', false, kMaxSet},
          {"Custom A", '9', true, 0},
          {"Custom B", '0', true, 0},
      }} {
}

bool PowerModel::parse_status(std::string_view text) {
    std::array<ItemStatus, kItemCount> items{};
    std::string version;
    std::string governor_target;
    std::vector<std::string> governors;
    int backlight = -1;
    // An older helper has no such line: treat that as "not available".
    Autostart autostart = Autostart::Unavailable;
    int seen = 0;

    for (auto line : split(text, '\n')) {
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        const auto fields = split(line, '|');
        if (fields[0] == "zbo" && fields.size() >= 2) {
            version = std::string(fields[1]);
        } else if (fields[0] == "item" && fields.size() >= 5) {
            const int index = item_index(fields[1]);
            if (index < 0) {
                continue;
            }
            auto& item = items[static_cast<std::size_t>(index)];
            item.state = fields[2] == "on"    ? ItemState::On
                         : fields[2] == "off" ? ItemState::Off
                                              : ItemState::Unavailable;
            item.managed = fields[3] == "1";
            item.detail = std::string(fields[4]);
            ++seen;
        } else if (fields[0] == "governors" && fields.size() >= 3) {
            governor_target = std::string(fields[1]);
            for (const auto name : split(fields[2], ',')) {
                if (!name.empty()) {
                    governors.emplace_back(name);
                }
            }
        } else if (fields[0] == "backlight" && fields.size() >= 2 && !fields[1].empty()) {
            const std::string value(fields[1]);
            char* end = nullptr;
            const long parsed = std::strtol(value.c_str(), &end, 10);
            if (end && *end == '\0' && parsed >= 0 && parsed <= 100) {
                backlight = static_cast<int>(parsed);
            }
        }
        else if (fields[0] == "autostart" && fields.size() >= 2) {
            autostart = fields[1] == "on"    ? Autostart::On
                        : fields[1] == "off" ? Autostart::Off
                                             : Autostart::Unavailable;
        }
    }

    if (version.empty() || seen == 0) {
        return false;
    }
    items_ = std::move(items);
    helper_version_ = std::move(version);
    governor_target_ = std::move(governor_target);
    governors_ = std::move(governors);
    backlight_percent_ = backlight;
    autostart_ = autostart;
    status_valid_ = true;
    return true;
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
    const std::string temporary = path + ".tmp";
    {
        std::ofstream file(temporary, std::ios::trunc);
        if (!file || !(file << text.str()) || !file.flush()) {
            return false;
        }
    }
    return std::rename(temporary.c_str(), path.c_str()) == 0;
}

void CurrentAverager::start(int samples_wanted) {
    running_ = samples_wanted > 0;
    wanted_ = samples_wanted;
    taken_ = 0;
    sum_ = 0.0;
    missed_ = 0;
}

void CurrentAverager::cancel() {
    running_ = false;
    taken_ = 0;
    sum_ = 0.0;
    missed_ = 0;
}

void CurrentAverager::clear() {
    cancel();
    has_latest_ = false;
    has_previous_ = false;
}

bool CurrentAverager::miss() {
    if (!running_ || ++missed_ < kMaxMissed) {
        return false;
    }
    cancel();
    return true;
}

bool CurrentAverager::add(double milliamps) {
    if (!running_) {
        return false;
    }
    sum_ += milliamps;
    missed_ = 0;
    if (++taken_ < wanted_) {
        return false;
    }
    running_ = false;
    if (has_latest_) {
        previous_ = latest_;
        has_previous_ = true;
    }
    latest_ = sum_ / taken_;
    has_latest_ = true;
    return true;
}

} // namespace model
