#pragma once
#include <optional>
#include <string>
#include <vector>

#include "batto/device.h"

namespace batto::lx {

// One row of the flyout card: a connected, visible device, as the Windows card shows it.
struct FlyoutRow {
    std::string id;
    std::string name;
    std::string statusText;           // always "Conectado": disconnected devices are not listed
    std::optional<int> level;         // battery percent, when known
    std::string colorHex;             // ring and percent colour, from the battery band
    DeviceType type = DeviceType::Generic;
};

// Rows for the card, in the order given. Disconnected devices are skipped.
std::vector<FlyoutRow> BuildFlyoutRows(const std::vector<const DeviceInfo*>& devices);

}  // namespace batto::lx
