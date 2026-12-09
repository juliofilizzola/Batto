#include "batto/linux/notifier.h"

#include <systemd/sd-bus.h>

#include <cstdint>

namespace batto::lx {
namespace {

constexpr const char* kAppName = "Batto";
constexpr const char* kService = "org.freedesktop.Notifications";
constexpr const char* kPath = "/org/freedesktop/Notifications";
constexpr const char* kInterface = "org.freedesktop.Notifications";
constexpr const char* kMember = "Notify";
constexpr const char* kWarningIcon = "battery-caution";
constexpr const char* kInfoIcon = "bluetooth";
constexpr uint32_t kReplaceNothing = 0;   // new notification every time
constexpr int32_t kServerDefaultTimeout = -1;

}  // namespace

NotifyArgs NotifyArgsFor(const NotificationPayload& payload) {
    NotifyArgs args;
    args.appName = kAppName;
    args.icon = payload.isWarning ? kWarningIcon : kInfoIcon;
    args.summary = payload.title;
    args.body = payload.message;
    return args;
}

void Notifier::Notify(const NotificationPayload& payload) {
    const NotifyArgs args = NotifyArgsFor(payload);

    sd_bus_message* m = nullptr;
    if (sd_bus_message_new_method_call(session_.Raw(), &m, kService, kPath, kInterface, kMember) < 0) return;

    // Notify(app_name s, replaces_id u, app_icon s, summary s, body s, actions as, hints a{sv}, timeout i)
    bool ok = sd_bus_message_append(m, "susss", args.appName.c_str(), kReplaceNothing, args.icon.c_str(),
                                    args.summary.c_str(), args.body.c_str()) >= 0;
    if (ok) ok = sd_bus_message_open_container(m, 'a', "s") >= 0 && sd_bus_message_close_container(m) >= 0;
    if (ok) ok = sd_bus_message_open_container(m, 'a', "{sv}") >= 0 && sd_bus_message_close_container(m) >= 0;
    if (ok) ok = sd_bus_message_append(m, "i", kServerDefaultTimeout) >= 0;

    // Fire and forget: the reply (or the lack of a daemon) does not change what Batto does next.
    if (ok) sd_bus_send(session_.Raw(), m, nullptr);
    sd_bus_message_unref(m);
}

}  // namespace batto::lx
