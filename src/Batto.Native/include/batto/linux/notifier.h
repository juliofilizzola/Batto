#pragma once
#include <string>

#include "batto/linux/loop.h"
#include "batto/notifications.h"

namespace batto::lx {

// Arguments of org.freedesktop.Notifications.Notify, without the fixed ones (replace id 0, no actions, no hints).
struct NotifyArgs {
    std::string appName;
    std::string icon;
    std::string summary;
    std::string body;
};

NotifyArgs NotifyArgsFor(const NotificationPayload& payload);

// Shows desktop notifications through org.freedesktop.Notifications on the session bus.
// A missing notification daemon is not an error: the alert is skipped.
class Notifier {
public:
    explicit Notifier(Bus& session) : session_(session) {}
    void Notify(const NotificationPayload& payload);

private:
    Bus& session_;
};

}  // namespace batto::lx
