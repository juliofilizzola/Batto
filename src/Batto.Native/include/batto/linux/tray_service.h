#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "batto/linux/loop.h"
#include "batto/linux/ring_raster.h"
#include "batto/linux/tray_model.h"

// Opaque sd-bus handles.
struct sd_bus_slot;
struct sd_bus_message;
struct sd_bus_error;

namespace batto::lx {

// Label as dbusmenu shows it: "_" is the mnemonic marker, so a literal underscore is doubled.
std::string EscapeMenuLabel(std::string_view label);

// StatusNotifierItem (icon, tooltip, status) and its com.canonical.dbusmenu menu, on the session bus.
// Registers with the StatusNotifierWatcher again whenever the watcher appears. Runs on the loop thread.
class TrayService {
public:
    TrayService(Bus& session, TrayMenu& menu, std::function<bool()> autostartEnabled);
    ~TrayService();
    TrayService(const TrayService&) = delete;
    TrayService& operator=(const TrayService&) = delete;

    // Claims the item bus name and exports both objects. False when the name is already taken.
    bool Start();

    // Runs when the host reports a click on the item (Activate), e.g. to toggle the flyout.
    void SetOnActivate(std::function<void(int x, int y)> fn) { onActivate_ = std::move(fn); }

    // New icon and tooltip. Signals are sent only when the content differs from the last call.
    void Update(const std::vector<IconPixmap>& icons, const std::string& tooltipText);

    // Object paths and service names (public for tests and diagnostics).
    static constexpr const char* kItemPath = "/StatusNotifierItem";
    static constexpr const char* kMenuPath = "/MenuBar";

    // sd-bus entry points, referenced by the vtables. Not for direct use.
    static int OnItemActivate(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnItemNoop(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnMenuGetLayout(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnMenuGetGroupProperties(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnMenuGetProperty(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnMenuEvent(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnMenuEventGroup(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnMenuAboutToShow(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnRegistered(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnWatcherOwnerChanged(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int GetIconPixmap(sd_bus* bus, const char* path, const char* iface, const char* property,
                             sd_bus_message* reply, void* userdata, sd_bus_error* error);
    static int GetToolTip(sd_bus* bus, const char* path, const char* iface, const char* property,
                          sd_bus_message* reply, void* userdata, sd_bus_error* error);

private:
    void RegisterWithWatcher();
    void RebuildMenu();
    void EmitLayoutUpdated();

    Bus& session_;
    TrayMenu& menu_;
    std::function<bool()> autostartEnabled_;
    std::function<void(int, int)> onActivate_;
    std::string serviceName_;
    MenuItem root_;
    unsigned int revision_ = 1;
    std::vector<IconPixmap> icons_;
    std::string tooltipText_;
    std::vector<sd_bus_slot*> slots_;
};

}  // namespace batto::lx
