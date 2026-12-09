#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "batto/device.h"
#include "batto/monitor.h"

namespace batto::lx {

// One entry of the tray menu, in dbusmenu terms. Ids are assigned by TrayMenu::Build and valid until the next Build.
struct MenuItem {
    int id = 0;
    std::string label;
    bool enabled = true;
    bool separator = false;
    std::optional<bool> checked;  // present only on check items
    std::vector<MenuItem> children;
};

// What the menu items do. Implemented by the composition root (main).
struct TrayActions {
    std::function<void()> refreshAll;
    std::function<void()> quit;
    std::function<void(bool enabled)> setAutostart;
};

// Builds the tray menu from the device monitor, with the same sections as the Windows tray menu, plus the
// per-device submenus that replace the Windows flyout controls. Runs on the loop thread.
class TrayMenu {
public:
    TrayMenu(DeviceMonitor& monitor, TrayActions actions);

    MenuItem Build(bool autostartEnabled);

    // Runs the action of an id from the last Build. False when the id is unknown.
    bool Activate(int id);

private:
    int NewId();
    int Register(std::function<void()> action);  // new id that runs `action` on Activate

    DeviceMonitor& monitor_;
    TrayActions actions_;
    std::map<int, std::function<void()>> actionById_;
    int nextId_ = 1;
};

// Tooltip text: one "Name  NN%" line per device, "--" when there is no reading.
std::string BuildTooltip(const std::vector<const DeviceInfo*>& devices);

}  // namespace batto::lx
