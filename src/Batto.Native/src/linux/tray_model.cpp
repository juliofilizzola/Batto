#include "batto/linux/tray_model.h"

#include <utility>

namespace batto::lx {
namespace {

constexpr int kRootId = 0;
constexpr int kFirstItemId = 1;

constexpr DeviceType kDeviceTypes[] = {
    DeviceType::Generic, DeviceType::Headphones, DeviceType::Headset, DeviceType::Speaker, DeviceType::Mouse,
    DeviceType::Keyboard, DeviceType::Gamepad, DeviceType::Phone, DeviceType::Pen,
};

MenuItem Make(int id, std::string label) {
    MenuItem item;
    item.id = id;
    item.label = std::move(label);
    return item;
}

}  // namespace

TrayMenu::TrayMenu(DeviceMonitor& monitor, TrayActions actions) : monitor_(monitor), actions_(std::move(actions)) {}

int TrayMenu::NewId() {
    return nextId_++;
}

int TrayMenu::Register(std::function<void()> action) {
    const int id = NewId();
    actionById_[id] = std::move(action);
    return id;
}

bool TrayMenu::Activate(int id) {
    auto it = actionById_.find(id);
    if (it == actionById_.end()) return false;
    it->second();
    return true;
}

MenuItem TrayMenu::Build(bool autostartEnabled) {
    actionById_.clear();
    nextId_ = kFirstItemId;  // every item of the tree gets its own id: dbusmenu addresses items by id

    MenuItem root = Make(kRootId, "");

    root.children.push_back(Make(Register(actions_.refreshAll), "Atualizar Todos os Dispositivos"));

    MenuItem autostart = Make(Register([this, autostartEnabled] { actions_.setAutostart(!autostartEnabled); }),
                              "Iniciar com a sessão");
    autostart.checked = autostartEnabled;
    root.children.push_back(autostart);

    MenuItem separatorA;
    separatorA.id = NewId();
    separatorA.separator = true;
    root.children.push_back(separatorA);

    // Visible devices: visibility and type, which the Windows app keeps in its flyout.
    MenuItem shown = Make(NewId(), "Dispositivos");
    const auto devices = monitor_.OrderedDevices();
    std::vector<const DeviceInfo*> visible;
    for (const DeviceInfo* d : devices) {
        if (d->isTrayVisible) visible.push_back(d);
    }
    if (devices.empty()) {
        MenuItem none = Make(NewId(), "Nenhum dispositivo pareado");
        none.enabled = false;
        shown.children.push_back(none);
    } else if (visible.empty()) {
        MenuItem none = Make(NewId(), "Nenhum dispositivo no tray");
        none.enabled = false;
        shown.children.push_back(none);
    } else {
        for (const DeviceInfo* d : visible) {
            const std::string id = d->id;

            MenuItem hide = Make(Register([this, id] { monitor_.SetTrayVisibility(id, false); }), "Mostrar no tray");
            hide.checked = true;

            MenuItem typeMenu = Make(NewId(), "Tipo");
            for (DeviceType type : kDeviceTypes) {
                MenuItem choice = Make(Register([this, id, type] { monitor_.SetType(id, type); }),
                                       std::string(TypeLabel(type)));
                choice.checked = d->type == type;
                typeMenu.children.push_back(choice);
            }

            MenuItem device = Make(NewId(), d->name);
            device.children = {hide, typeMenu};
            shown.children.push_back(device);
        }
    }
    root.children.push_back(shown);

    MenuItem separatorB;
    separatorB.id = NewId();
    separatorB.separator = true;
    root.children.push_back(separatorB);

    // Hidden devices: the way back to the tray.
    MenuItem hidden = Make(NewId(), "Dispositivos ocultos");
    bool anyHidden = false;
    for (const DeviceInfo* d : devices) {
        if (d->isTrayVisible) continue;
        anyHidden = true;
        const std::string id = d->id;
        MenuItem show = Make(Register([this, id] { monitor_.SetTrayVisibility(id, true); }), "Mostrar dispositivo");
        MenuItem device = Make(NewId(), d->name);
        device.children = {show};
        hidden.children.push_back(device);
    }
    if (!anyHidden) {
        MenuItem none = Make(NewId(), "Nenhum dispositivo oculto");
        none.enabled = false;
        hidden.children.push_back(none);
    }
    root.children.push_back(hidden);

    MenuItem separatorC;
    separatorC.id = NewId();
    separatorC.separator = true;
    root.children.push_back(separatorC);

    root.children.push_back(Make(Register(actions_.quit), "Sair do Batto"));
    return root;
}

std::string BuildTooltip(const std::vector<const DeviceInfo*>& devices) {
    if (devices.empty()) return "Nenhum dispositivo conectado";

    std::string text;
    for (size_t i = 0; i < devices.size(); ++i) {
        if (i > 0) text += '\n';
        const DeviceInfo& d = *devices[i];
        text += d.name + "  ";
        text += d.batteryLevel ? std::to_string(*d.batteryLevel) + "%" : std::string("--");
    }
    return text;
}

}  // namespace batto::lx
