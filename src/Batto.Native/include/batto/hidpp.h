#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <array>

// HID++ 2.0 long reports (20 bytes). Port of HidppProtocol (C#).
namespace batto::hidpp {

inline constexpr uint16_t kVendorId = 0x046D;
inline constexpr uint8_t kLongReportId = 0x11;
inline constexpr size_t kLongReportLength = 20;

inline constexpr uint8_t kRootFeatureIndex = 0x00;
inline constexpr uint8_t kErrorFeatureIndex = 0xFF;
inline constexpr uint8_t kRootGetFeatureFunction = 0x00;

inline constexpr uint16_t kFeatureUnifiedBattery = 0x1004;
inline constexpr uint8_t kBatteryGetStatusFunction = 0x01;

inline constexpr uint16_t kFeatureDeviceName = 0x0005;
inline constexpr uint8_t kNameGetCountFunction = 0x00;
inline constexpr uint8_t kNameGetCharFunction = 0x01;

inline constexpr uint8_t kSoftwareId = 0x01;

using Report = std::array<uint8_t, kLongReportLength>;

Report BuildRequest(uint8_t deviceIndex, uint8_t featureIndex, uint8_t function,
                    std::span<const uint8_t> parameters = {});
bool IsReplyFor(std::span<const uint8_t> report, uint8_t deviceIndex, uint8_t featureIndex, uint8_t function);
bool IsError(std::span<const uint8_t> report);
std::optional<uint8_t> ParseFeatureIndex(std::span<const uint8_t> reply);
std::optional<int> ParseBatteryPercent(std::span<const uint8_t> reply);
int ParseNameLength(std::span<const uint8_t> reply);
std::string ParseNameChunk(std::span<const uint8_t> reply);

}  // namespace batto::hidpp
