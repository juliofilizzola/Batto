#include "batto/presence.h"

namespace batto {

bool IsConsideredConnected(bool answeredNow,
                           std::optional<std::chrono::steady_clock::time_point> lastReply,
                           std::chrono::steady_clock::time_point now) {
    if (answeredNow) return true;
    return lastReply && (now - *lastReply) < kPresenceGracePeriod;
}

}  // namespace batto
