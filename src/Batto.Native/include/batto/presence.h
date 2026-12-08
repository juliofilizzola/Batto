#pragma once
#include <chrono>
#include <optional>

namespace batto {

// A silent receiver slot stays connected for this long after its last reply. Port of LogitechPresence (C#).
inline constexpr auto kPresenceGracePeriod = std::chrono::minutes(5);

bool IsConsideredConnected(bool answeredNow,
                           std::optional<std::chrono::system_clock::time_point> lastReply,
                           std::chrono::system_clock::time_point now);

}  // namespace batto
