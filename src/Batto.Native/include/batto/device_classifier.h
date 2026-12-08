#pragma once
#include <string_view>
#include "batto/battery.h"

namespace batto {

// Guesses the device type from its name. Port of DeviceClassifier.ClassifyDeviceType (C#).
// Matching is ASCII case-insensitive; non-ASCII letters are compared byte for byte.
DeviceType ClassifyDeviceType(std::string_view name);

}  // namespace batto
