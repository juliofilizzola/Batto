#include "batto/linux/flyout_model.h"

#include <algorithm>

#include "batto/battery.h"

namespace batto::lx {
namespace {

constexpr const char* kConnectedText = "Conectado";

}  // namespace

std::vector<FlyoutRow> BuildFlyoutRows(const std::vector<const DeviceInfo*>& devices) {
    std::vector<FlyoutRow> rows;
    rows.reserve(devices.size());
    for (const DeviceInfo* d : devices) {
        if (!d->isConnected) continue;

        FlyoutRow row;
        row.id = d->id;
        row.name = d->name;
        row.statusText = kConnectedText;
        row.type = d->type;
        if (d->batteryLevel) {
            row.level = std::clamp(*d->batteryLevel, 0, 100);
        }
        row.colorHex = std::string(GetHexColor(GetFaixa(row.level)));
        rows.push_back(std::move(row));
    }
    return rows;
}

}  // namespace batto::lx
