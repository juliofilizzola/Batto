#include "batto/hidpp.h"

#include <algorithm>

namespace batto::hidpp {

Report BuildRequest(uint8_t deviceIndex, uint8_t featureIndex, uint8_t function,
                    std::span<const uint8_t> parameters) {
    Report report{};
    report[0] = kLongReportId;
    report[1] = deviceIndex;
    report[2] = featureIndex;
    report[3] = static_cast<uint8_t>((function << 4) | kSoftwareId);
    // Parameters beyond the 16 payload bytes are dropped, as in earlier versions.
    size_t count = std::min(parameters.size(), kLongReportLength - 4);
    std::copy_n(parameters.begin(), count, report.begin() + 4);
    return report;
}

bool IsReplyFor(std::span<const uint8_t> r, uint8_t deviceIndex, uint8_t featureIndex, uint8_t function) {
    if (r.size() < 7 || r[0] != kLongReportId || r[1] != deviceIndex) return false;
    if (r[2] == kErrorFeatureIndex) {
        return r[3] == featureIndex && (r[4] >> 4) == function;
    }
    return r[2] == featureIndex && (r[3] >> 4) == function;
}

bool IsError(std::span<const uint8_t> r) {
    return r.size() > 2 && r[2] == kErrorFeatureIndex;
}

std::optional<uint8_t> ParseFeatureIndex(std::span<const uint8_t> reply) {
    if (IsError(reply) || reply.size() < 5 || reply[4] == 0) return std::nullopt;
    return reply[4];
}

std::optional<int> ParseBatteryPercent(std::span<const uint8_t> reply) {
    if (IsError(reply) || reply.size() < 5) return std::nullopt;
    int percent = reply[4];
    if (percent > 100) return std::nullopt;
    return percent;
}

int ParseNameLength(std::span<const uint8_t> reply) {
    if (IsError(reply) || reply.size() < 5) return 0;
    return reply[4];
}

std::string ParseNameChunk(std::span<const uint8_t> reply) {
    std::string out;
    if (IsError(reply)) return out;
    for (size_t i = 4; i < reply.size() && reply[i] != 0; ++i) {
        out.push_back(static_cast<char>(reply[i]));
    }
    return out;
}

}  // namespace batto::hidpp
