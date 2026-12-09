#include <filesystem>
#include <string>
#include <vector>

#include "batto/linux/tray_model.h"
#include "batto/monitor.h"
#include "batto/notifications.h"
#include "batto/settings.h"
#include "check.h"

using namespace batto;
using namespace batto::lx;
namespace fs = std::filesystem;

namespace {

// A settings path that is empty at the start of every test: the monitor saves choices there, so a leftover
// file from an earlier run would change what the test sees.
std::string FreshSettingsPath() {
    fs::path path = fs::temp_directory_path() / "batto-tray-test" / "settings.json";
    std::error_code ec;
    fs::remove(path, ec);
    return path.string();
}

struct Fixture {
    Fixture()
        : store(FreshSettingsPath()),
          notifications(store.Settings(), [](const NotificationPayload&) {}),
          monitor(store, notifications) {}

    SettingsStore store;
    NotificationManager notifications;
    DeviceMonitor monitor;
};

// Id of the first item with this label, searching depth first; -1 when absent.
int IdOf(const MenuItem& item, const std::string& label) {
    if (item.label == label) return item.id;
    for (const auto& child : item.children) {
        int id = IdOf(child, label);
        if (id >= 0) return id;
    }
    return -1;
}

const MenuItem& ChildNamed(const MenuItem& item, const std::string& label) {
    for (const auto& child : item.children) {
        if (child.label == label) return child;
    }
    static const MenuItem missing;
    return missing;
}

DeviceInfo Device(const std::string& id, const std::string& name, bool connected) {
    DeviceInfo d;
    d.id = id;
    d.name = name;
    d.isConnected = connected;
    return d;
}

TrayActions RecordingActions(int& refreshes, int& quits, std::optional<bool>& autostart) {
    TrayActions actions;
    actions.refreshAll = [&refreshes] { ++refreshes; };
    actions.quit = [&quits] { ++quits; };
    actions.setAutostart = [&autostart](bool enabled) { autostart = enabled; };
    return actions;
}

void TestEmptyMenu() {
    Fixture f;
    int refreshes = 0, quits = 0;
    std::optional<bool> autostart;
    TrayMenu menu(f.monitor, RecordingActions(refreshes, quits, autostart));

    MenuItem root = menu.Build(false);
    CHECK(root.children.size() == 8);
    if (root.children.size() != 8) return;
    CHECK(root.children[0].label == "Atualizar Todos os Dispositivos");
    CHECK(root.children[1].label == "Iniciar com a sessão");
    CHECK(root.children[1].checked == std::optional<bool>(false));
    CHECK(root.children[2].separator);
    CHECK(root.children[3].label == "Dispositivos");
    CHECK(root.children[3].children.size() == 1);
    CHECK(root.children[3].children[0].label == "Nenhum dispositivo pareado");
    CHECK(!root.children[3].children[0].enabled);
    CHECK(root.children[4].separator);
    CHECK(root.children[5].label == "Dispositivos ocultos");
    CHECK(root.children[5].children[0].label == "Nenhum dispositivo oculto");
    CHECK(!root.children[5].children[0].enabled);
    CHECK(root.children[6].separator);
    CHECK(root.children[7].label == "Sair do Batto");

    CHECK(menu.Build(true).children[1].checked == std::optional<bool>(true));
}

void TestMenuWithDevices() {
    Fixture f;
    f.monitor.OnDiscovered(Device("bluez:AA", "Fone XM5", true));
    f.monitor.OnDiscovered(Device("bluez:BB", "Mouse MX", true));
    f.monitor.SetType("bluez:AA", DeviceType::Headphones);
    f.monitor.SetTrayVisibility("bluez:BB", false);

    int refreshes = 0, quits = 0;
    std::optional<bool> autostart;
    TrayMenu menu(f.monitor, RecordingActions(refreshes, quits, autostart));
    MenuItem root = menu.Build(false);

    const MenuItem& shown = root.children[3];
    CHECK(shown.children.size() == 1);
    if (shown.children.size() == 1) {
        const MenuItem& fone = shown.children[0];
        CHECK(fone.label == "Fone XM5");
        CHECK(ChildNamed(fone, "Mostrar no tray").checked == std::optional<bool>(true));
        const MenuItem& tipo = ChildNamed(fone, "Tipo");
        CHECK(tipo.children.size() == 9);
        CHECK(ChildNamed(tipo, "Fone de ouvido").checked == std::optional<bool>(true));
        CHECK(ChildNamed(tipo, "Mouse").checked == std::optional<bool>(false));
    }

    const MenuItem& hidden = root.children[5];
    CHECK(hidden.children.size() == 1);
    if (hidden.children.size() == 1) {
        CHECK(hidden.children[0].label == "Mouse MX");
        CHECK(ChildNamed(hidden.children[0], "Mostrar dispositivo").label == "Mostrar dispositivo");
    }
}

void TestActions() {
    Fixture f;
    f.monitor.OnDiscovered(Device("bluez:AA", "Fone XM5", true));
    f.monitor.OnDiscovered(Device("bluez:BB", "Mouse MX", true));
    f.monitor.SetTrayVisibility("bluez:BB", false);

    int refreshes = 0, quits = 0;
    std::optional<bool> autostart;
    TrayMenu menu(f.monitor, RecordingActions(refreshes, quits, autostart));
    MenuItem root = menu.Build(false);

    CHECK(menu.Activate(IdOf(root, "Mostrar no tray")));
    CHECK(f.monitor.Find("bluez:AA")->isTrayVisible == false);

    CHECK(menu.Activate(IdOf(root, "Mostrar dispositivo")));
    CHECK(f.monitor.Find("bluez:BB")->isTrayVisible == true);

    CHECK(menu.Activate(IdOf(root, "Headset")));
    CHECK(f.monitor.Find("bluez:AA")->type == DeviceType::Headset);

    CHECK(menu.Activate(IdOf(root, "Atualizar Todos os Dispositivos")));
    CHECK(refreshes == 1);

    CHECK(menu.Activate(IdOf(root, "Iniciar com a sessão")));
    CHECK(autostart == std::optional<bool>(true));

    CHECK(menu.Activate(IdOf(root, "Sair do Batto")));
    CHECK(quits == 1);

    CHECK(!menu.Activate(999999));
}

void TestTooltip() {
    DeviceInfo fone = Device("bluez:AA", "Fone XM5", true);
    fone.batteryLevel = 82;
    DeviceInfo mouse = Device("bluez:BB", "Mouse MX", true);
    std::vector<const DeviceInfo*> devices{&fone, &mouse};

    CHECK(BuildTooltip(devices) == "Fone XM5  82%\nMouse MX  --");
    CHECK(BuildTooltip({}) == "Nenhum dispositivo conectado");
}

void TestIdsNotReusedAfterRebuild() {
    Fixture f;
    int quits = 0;
    TrayActions actions;
    actions.refreshAll = [] {};
    actions.quit = [&quits] { ++quits; };
    actions.setAutostart = [](bool) {};
    TrayMenu menu(f.monitor, actions);

    const int oldQuit = IdOf(menu.Build(false), "Sair do Batto");
    MenuItem rebuilt = menu.Build(false);
    // A client that still holds the old layout must not reach a different item with the same id.
    CHECK(IdOf(rebuilt, "Sair do Batto") > oldQuit);
    CHECK(!menu.Activate(oldQuit));
    CHECK(quits == 0);
}

}  // namespace

void RunTrayModelTests() {
    TestEmptyMenu();
    TestMenuWithDevices();
    TestActions();
    TestTooltip();
    TestIdsNotReusedAfterRebuild();
}
