#pragma once
#include <optional>
#include <string_view>

namespace batto {

// Battery bands used for ring colours and alerts. Same thresholds as BatteryRangeHelper (C#).
enum class BatteryFaixa { Unknown, Critical, Low, Medium, High };

enum class DeviceType { Generic, Headphones, Headset, Speaker, Mouse, Keyboard, Gamepad, Phone, Pen };

BatteryFaixa GetFaixa(std::optional<int> level);
std::string_view GetHexColor(BatteryFaixa faixa);
std::string_view GetLabel(BatteryFaixa faixa);
std::string_view TypeGlyph(DeviceType type);
std::string_view TypeLabel(DeviceType type);  // label in the type picker

}  // namespace batto
