#pragma once
#include <chrono>
#include <optional>

namespace batto {

// A silent receiver slot stays connected for this long after its last reply.
inline constexpr auto kPresenceGracePeriod = std::chrono::minutes(5);

bool IsConsideredConnected(bool answeredNow,
                           std::optional<std::chrono::steady_clock::time_point> lastReply,
                           std::chrono::steady_clock::time_point now);

}  // namespace batto
