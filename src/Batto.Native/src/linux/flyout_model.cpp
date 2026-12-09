#include "batto/linux/flyout_model.h"

#include <algorithm>
#include <cstdio>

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

namespace {

// JSON string body: escapes quotes, backslashes and control characters.
std::string JsonEscape(const std::string& text) {
    std::string out;
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned char>(c));
                    out += buffer;
                } else {
                    out += c;
                }
        }
    }
    return out;
}

const char* TypeName(DeviceType type) {
    switch (type) {
        case DeviceType::Headphones: return "headphones";
        case DeviceType::Headset: return "headset";
        case DeviceType::Speaker: return "speaker";
        case DeviceType::Mouse: return "mouse";
        case DeviceType::Keyboard: return "keyboard";
        case DeviceType::Gamepad: return "gamepad";
        case DeviceType::Phone: return "phone";
        case DeviceType::Pen: return "pen";
        default: return "generic";
    }
}

}  // namespace

std::string FlyoutRowsToJson(const std::vector<FlyoutRow>& rows) {
    std::string out = "[";
    for (size_t i = 0; i < rows.size(); ++i) {
        const FlyoutRow& row = rows[i];
        if (i > 0) out += ",";
        out += "{\"name\":\"" + JsonEscape(row.name) + "\"";
        out += ",\"status\":\"" + JsonEscape(row.statusText) + "\"";
        out += ",\"level\":" + (row.level ? std::to_string(*row.level) : std::string("null"));
        out += ",\"color\":\"" + JsonEscape(row.colorHex) + "\"";
        out += ",\"type\":\"" + std::string(TypeName(row.type)) + "\"}";
    }
    return out + "]";
}

}  // namespace batto::lx
