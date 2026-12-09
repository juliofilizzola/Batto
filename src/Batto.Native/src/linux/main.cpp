// Linux composition root: wires the core, the BlueZ and Logitech sources, the tray item and the notifier.
// No window. The tray menu and the tooltip are the whole interface.
#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>
#include <pthread.h>
#include <signal.h>
#include <sys/signalfd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "batto/device_classifier.h"
#include "batto/linux/bluez_model.h"
#include "batto/linux/bluez_source.h"
#include "batto/linux/flyout_model.h"
#include "batto/linux/flyout_service.h"
#include "batto/linux/flyout_window.h"
#include "batto/linux/gtk_bridge.h"
#include "batto/linux/logitech_scanner.h"
#include "batto/linux/loop.h"
#include "batto/linux/notifier.h"
#include "batto/linux/ring_raster.h"
#include "batto/linux/system.h"
#include "batto/linux/tray_model.h"
#include "batto/linux/tray_service.h"
#include "batto/monitor.h"
#include "batto/notifications.h"
#include "batto/settings.h"

namespace batto::lx {
namespace {

constexpr const char* kInstanceName = "org.batto.Batto";
constexpr const char* kProbeArgument = "--probe-bluez";
constexpr auto kProbeDuration = std::chrono::seconds(10);
constexpr int kTrayIconSizes[] = {16, 22, 24};
constexpr int kMinTrayIcons = 1;
constexpr int kMinRefreshSeconds = 15;  // same floor as Windows: each refresh reopens the Logitech receivers

std::string EnvOrEmpty(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

// Writes the devices the Plasma widget shows: $XDG_RUNTIME_DIR/batto/devices.json, replaced atomically.
void WriteDevicesFile(const std::string& json) {
    const std::string runtime = EnvOrEmpty("XDG_RUNTIME_DIR");
    if (runtime.empty()) return;
    const std::filesystem::path folder = std::filesystem::path(runtime) / "batto";
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const std::filesystem::path temp = folder / "devices.json.tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out << json;
        if (!out) return;
    }
    std::filesystem::rename(temp, folder / "devices.json", ec);
}

// Debug aid: prints BlueZ devices for ten seconds and exits.
int RunBluezProbe() {
    EventLoop loop;
    auto systemBus = Bus::OpenSystem(loop);
    if (!systemBus) {
        std::fprintf(stderr, "batto: system bus unavailable\n");
        return 1;
    }

    BluezSource source(*systemBus);
    source.OnDiscovered([](DeviceInfo d) {
        std::printf("discovered | %s | %s | conectado=%s\n", d.id.c_str(), d.name.c_str(),
                    d.isConnected ? "sim" : "nao");
    });
    source.OnUpdated([](const std::string& id, std::optional<bool> connected, std::optional<BatteryReading> battery) {
        if (battery) {
            std::printf("battery    | %s | %d%%\n", id.c_str(), battery->level);
        } else {
            std::printf("updated    | %s | conectado=%s\n", id.c_str(),
                        connected ? (*connected ? "sim" : "nao") : "-");
        }
    });
    source.OnRemoved([](const std::string& id) { std::printf("removed    | %s\n", id.c_str()); });
    source.Start();
    loop.SetRepeating(kProbeDuration, [&loop] { loop.Quit(0); });
    return loop.Run();
}

int OnTerminationSignal(sd_event_source*, const struct signalfd_siginfo*, void* userdata) {
    static_cast<EventLoop*>(userdata)->Quit(0);
    return 0;
}

// Signals must be blocked before sd-event can take them through a signalfd.
void InstallSignalHandlers(EventLoop& loop) {
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);
    sd_event_add_signal(loop.Raw(), nullptr, SIGINT, OnTerminationSignal, &loop);
    sd_event_add_signal(loop.Raw(), nullptr, SIGTERM, OnTerminationSignal, &loop);
}

int RunApp(const std::string& configHome) {
    EventLoop loop;

    auto sessionBus = Bus::OpenUser(loop);
    if (!sessionBus) {
        std::fprintf(stderr, "batto: session bus unavailable\n");
        return 1;
    }
    // Without SD_BUS_NAME_QUEUE a second instance fails here instead of waiting for the first one to quit.
    if (int r = sd_bus_request_name(sessionBus->Raw(), kInstanceName, 0); r < 0) {
        if (r == -EEXIST) {
            std::fprintf(stderr, "O Batto já está em execução.\n");
            return 0;
        }
        std::fprintf(stderr, "batto: cannot claim %s (%d)\n", kInstanceName, r);
        return 1;
    }
    InstallSignalHandlers(loop);

    SettingsStore store(SettingsStore::DefaultPath());
    Notifier notifier(*sessionBus);
    NotificationManager notifications(store.Settings(), [&notifier](const NotificationPayload& p) {
        notifier.Notify(p);
    });
    DeviceMonitor monitor(store, notifications);
    LogitechScanner logitech;

    // Without a system bus the tray still runs, with the Logitech receivers only.
    auto systemBus = Bus::OpenSystem(loop);
    std::unique_ptr<BluezSource> bluez;
    if (systemBus) {
        bluez = std::make_unique<BluezSource>(*systemBus);
        bluez->OnDiscovered([&monitor](DeviceInfo d) { monitor.OnDiscovered(std::move(d)); });
        bluez->OnUpdated([&monitor](const std::string& id, std::optional<bool> connected,
                                    std::optional<BatteryReading> battery) {
            monitor.OnUpdated(id, connected, std::move(battery));
        });
        bluez->OnRemoved([&monitor, &notifications](const std::string& id) {
            monitor.OnRemoved(id);
            notifications.Forget(id);
        });
    }

    bool refreshing = false;
    std::thread worker;  // joined before the objects it uses are destroyed
    auto refreshAll = [&] {
        if (refreshing) return;
        refreshing = true;

        // BlueZ reads only its in-memory registry, so it runs here on the loop thread.
        std::vector<std::string> logitechIds;
        for (const std::string& id : monitor.Ids()) {
            if (AddressFromId(id)) {
                monitor.ApplyQueryResult(id, bluez ? bluez->ReadBattery(id) : std::nullopt);
            } else if (LogitechScanner::IsLogitechId(id)) {
                logitechIds.push_back(id);
            }
        }

        // Logitech reads block on hidraw, so they run on a worker and come back through Post.
        if (worker.joinable()) worker.join();  // the previous worker already posted its last message
        worker = std::thread([&loop, &monitor, &logitech, &refreshing, ids = std::move(logitechIds)]() {
            std::vector<std::string> all = ids;
            for (const LogitechSlot& slot : logitech.Discover()) {
                all.push_back(slot.id);
                loop.Post([&monitor, slot] {
                    if (monitor.Find(slot.id)) return;
                    DeviceInfo d;
                    d.id = slot.id;
                    d.name = slot.name;
                    d.type = ClassifyDeviceType(slot.name);
                    d.isConnected = true;
                    monitor.OnDiscovered(std::move(d));
                });
            }
            for (const std::string& id : all) {
                auto level = logitech.ReadBattery(id);
                auto now = Clock::now();
                loop.Post([&monitor, id, level, now] { monitor.ApplyLogitechResult(id, level, now); });
            }
            loop.Post([&refreshing] { refreshing = false; });
        });
    };

    TrayActions actions;
    actions.refreshAll = refreshAll;
    actions.quit = [&loop] { loop.Quit(0); };
    actions.setAutostart = [&store, &configHome](bool enabled) {
        if (!SetAutostart(enabled, ExecutablePath(), configHome)) {
            LogCrash("autostart", enabled ? "could not enable" : "could not disable", configHome);
        }
        store.Mutable().startWithWindows = enabled;
        store.Save();
    };
    TrayMenu menu(monitor, actions);
    TrayService service(*sessionBus, menu, [&configHome] { return IsAutostartEnabled(configHome); });

    // Card: GTK is started on the first open, so the daemon stays small until the card is used.
    // Without a display the card is never created and the tray keeps working.
    GtkBridge gtk(loop);
    std::unique_ptr<FlyoutWindow> card;
    std::unique_ptr<FlyoutService> flyout;
    bool cardFailed = false;

    auto ensureCard = [&]() -> bool {
        if (card) return true;
        if (cardFailed) return false;
        if (!gtk.Init()) {
            cardFailed = true;
            std::fprintf(stderr, "batto: sem display; o cartão fica indisponível\n");
            return false;
        }
        card = std::make_unique<FlyoutWindow>();
        card->SetOnHover([&flyout](bool inside) { flyout->SetWindowHover(inside); });
        card->SetOnEscape([&flyout] { flyout->Escape(); });
        card->SetRows(BuildFlyoutRows(monitor.DevicesForTray()));
        return true;
    };

    flyout = std::make_unique<FlyoutService>(loop, *sessionBus, [&](bool visible, int iconX, int panelTop) {
        if (visible) {
            if (!ensureCard()) return;
            card->PlaceAbove(iconX, panelTop);
            card->Show();
        } else if (card) {
            card->Hide();
        }
        if (card) gtk.SetPumping(visible);
    });
    service.SetOnActivate([&flyout](int x, int y) {
        flyout->SetAnchor(x, y);
        flyout->Toggle();
    });

    // Ring and tooltip from the current devices. Called on every monitor change and once at start.
    auto publishTray = [&] {
        auto devices = monitor.DevicesForTray();
        const size_t limit = static_cast<size_t>(std::max(kMinTrayIcons, store.Settings().maxTrayIcons));
        if (devices.size() > limit) devices.resize(limit);

        std::vector<IconPixmap> icons;
        for (int size : kTrayIconSizes) icons.push_back(RenderRing(devices, size));
        service.Update(icons, BuildTooltip(monitor.DevicesForTray()));
        const auto rows = BuildFlyoutRows(monitor.DevicesForTray());
        if (card) card->SetRows(rows);
        WriteDevicesFile(FlyoutRowsToJson(rows));
    };
    monitor.SetChangedCallback(publishTray);

    if (!service.Start()) {
        std::fprintf(stderr, "batto: could not export the tray item\n");
        return 1;
    }
    if (!flyout->Start()) std::fprintf(stderr, "batto: could not export the flyout object\n");
    publishTray();
    if (bluez) bluez->Start();
    refreshAll();

    const auto period = std::chrono::seconds(std::max(kMinRefreshSeconds, store.Settings().refreshIntervalSeconds));
    loop.SetRepeating(period, refreshAll);

    const int code = loop.Run();
    logitech.RequestStop();  // the worker stops after its current request instead of finishing every slot
    if (worker.joinable()) worker.join();
    return code;
}

}  // namespace
}  // namespace batto::lx

int main(int argc, char** argv) {
    const std::string configHome = batto::lx::ResolveConfigHome(batto::lx::EnvOrEmpty("XDG_CONFIG_HOME"),
                                                                batto::lx::EnvOrEmpty("HOME"));
    try {
        for (int i = 1; i < argc; ++i) {
            if (std::string(argv[i]) == batto::lx::kProbeArgument) return batto::lx::RunBluezProbe();
        }
        // --minimized is accepted for the autostart entry; the app never opens a window anyway.
        return batto::lx::RunApp(configHome);
    } catch (const std::exception& e) {
        batto::lx::LogCrash("main", e.what(), configHome);
        std::fprintf(stderr, "batto: %s\n", e.what());
        return 1;
    }
}
