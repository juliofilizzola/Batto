#include "batto/linux/tray_service.h"

#include <systemd/sd-bus.h>
#include <systemd/sd-bus-vtable.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <string>
#include <vector>

namespace batto::lx {
namespace {

constexpr const char* kItemInterface = "org.kde.StatusNotifierItem";
constexpr const char* kMenuInterface = "com.canonical.dbusmenu";
constexpr const char* kWatcherService = "org.kde.StatusNotifierWatcher";
constexpr const char* kWatcherPath = "/StatusNotifierWatcher";
constexpr const char* kWatcherInterface = "org.kde.StatusNotifierWatcher";
constexpr const char* kRegisterMember = "RegisterStatusNotifierItem";
constexpr const char* kBusService = "org.freedesktop.DBus";
constexpr const char* kBusPath = "/org/freedesktop/DBus";
constexpr const char* kNameOwnerChangedMember = "NameOwnerChanged";
constexpr const char* kNamePrefix = "org.kde.StatusNotifierItem-";
constexpr const char* kNameSuffix = "-1";
constexpr const char* kItemTitle = "Batto";
constexpr const char* kCategory = "ApplicationStatus";
constexpr const char* kItemId = "batto";
constexpr const char* kStatusActive = "Active";
constexpr const char* kStatusNormal = "normal";
constexpr const char* kTextDirection = "ltr";
constexpr const char* kClickedEvent = "clicked";
constexpr const char* kSeparatorType = "separator";
constexpr const char* kSubmenuDisplay = "submenu";
constexpr const char* kCheckmarkType = "checkmark";
constexpr const char* kLabelKey = "label";
constexpr const char* kEnabledKey = "enabled";
constexpr const char* kTypeKey = "type";
constexpr const char* kChildrenDisplayKey = "children-display";
constexpr const char* kToggleTypeKey = "toggle-type";
constexpr const char* kToggleStateKey = "toggle-state";
constexpr const char* kUnknownPropertyError = "org.freedesktop.DBus.Error.UnknownProperty";
constexpr uint32_t kMenuVersion = 3;
constexpr int kRootId = 0;
constexpr int kUnlimitedDepth = -1;
constexpr int kNoDepthLeft = 0;

// ---- dbusmenu layout serialisation: (ia{sv}av) ----

int PutString(sd_bus_message* m, const char* key, const char* value) {
    return sd_bus_message_append(m, "{sv}", key, "s", value);
}

int PutBool(sd_bus_message* m, const char* key, bool value) {
    return sd_bus_message_append(m, "{sv}", key, "b", value ? 1 : 0);
}

int PutInt(sd_bus_message* m, const char* key, int value) {
    return sd_bus_message_append(m, "{sv}", key, "i", value);
}

int AppendProperties(sd_bus_message* m, const MenuItem& item) {
    if (item.separator) return PutString(m, kTypeKey, kSeparatorType);

    if (int r = PutString(m, kLabelKey, EscapeMenuLabel(item.label).c_str()); r < 0) return r;
    if (!item.enabled) {
        if (int r = PutBool(m, kEnabledKey, false); r < 0) return r;
    }
    if (!item.children.empty()) {
        if (int r = PutString(m, kChildrenDisplayKey, kSubmenuDisplay); r < 0) return r;
    }
    if (item.checked) {
        if (int r = PutString(m, kToggleTypeKey, kCheckmarkType); r < 0) return r;
        if (int r = PutInt(m, kToggleStateKey, *item.checked ? 1 : 0); r < 0) return r;
    }
    return 0;
}

// Appends one (ia{sv}av). `depth` is how many child levels to include; -1 means all.
int AppendItem(sd_bus_message* m, const MenuItem& item, int depth) {
    int r = sd_bus_message_open_container(m, 'r', "ia{sv}av");
    if (r < 0) return r;
    if (r = sd_bus_message_append_basic(m, 'i', &item.id); r < 0) return r;

    if (r = sd_bus_message_open_container(m, 'a', "{sv}"); r < 0) return r;
    if (r = AppendProperties(m, item); r < 0) return r;
    if (r = sd_bus_message_close_container(m); r < 0) return r;

    if (r = sd_bus_message_open_container(m, 'a', "v"); r < 0) return r;
    if (depth != kNoDepthLeft) {
        const int childDepth = depth < 0 ? kUnlimitedDepth : depth - 1;
        for (const MenuItem& child : item.children) {
            if (r = sd_bus_message_open_container(m, 'v', "(ia{sv}av)"); r < 0) return r;
            if (r = AppendItem(m, child, childDepth); r < 0) return r;
            if (r = sd_bus_message_close_container(m); r < 0) return r;
        }
    }
    if (r = sd_bus_message_close_container(m); r < 0) return r;  // a v
    return sd_bus_message_close_container(m);                    // r
}

const MenuItem* FindItem(const MenuItem& item, int id) {
    if (item.id == id) return &item;
    for (const MenuItem& child : item.children) {
        if (const MenuItem* found = FindItem(child, id)) return found;
    }
    return nullptr;
}

// ---- StatusNotifierItem icon: a(iiay) ----

int AppendPixmaps(sd_bus_message* m, const std::vector<IconPixmap>& icons) {
    int r = sd_bus_message_open_container(m, 'a', "(iiay)");
    if (r < 0) return r;
    for (const IconPixmap& img : icons) {
        if (r = sd_bus_message_open_container(m, 'r', "iiay"); r < 0) return r;
        if (r = sd_bus_message_append(m, "ii", img.width, img.height); r < 0) return r;
        if (r = sd_bus_message_append_array(m, 'y', img.argb.data(), img.argb.size()); r < 0) return r;
        if (r = sd_bus_message_close_container(m); r < 0) return r;
    }
    return sd_bus_message_close_container(m);
}

bool SamePixmaps(const std::vector<IconPixmap>& a, const std::vector<IconPixmap>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].width != b[i].width || a[i].height != b[i].height || a[i].argb != b[i].argb) return false;
    }
    return true;
}

// Replies to a method call with no arguments.
int ReplyEmpty(sd_bus_message* m) {
    return sd_bus_reply_method_return(m, "");
}

// Sends an empty array reply of the given element type.
int ReplyEmptyArray(sd_bus_message* m, const char* elementSignature) {
    sd_bus_message* reply = nullptr;
    if (int r = sd_bus_message_new_method_return(m, &reply); r < 0) return r;
    int r = sd_bus_message_open_container(reply, 'a', elementSignature);
    if (r >= 0) r = sd_bus_message_close_container(reply);
    if (r >= 0) r = sd_bus_send(nullptr, reply, nullptr);
    sd_bus_message_unref(reply);
    return r;
}

// Reads one (isvu) event and reports whether it is a click on an item.
bool ReadClick(sd_bus_message* m, int32_t& id) {
    const char* eventId = nullptr;
    if (sd_bus_message_read(m, "is", &id, &eventId) < 0) return false;
    if (sd_bus_message_skip(m, "vu") < 0) return false;
    return std::string_view(eventId) == kClickedEvent;
}

// ---- vtables ----

int GetCategory(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 's', kCategory);
}
int GetItemId(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 's', kItemId);
}
int GetTitle(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 's', kItemTitle);
}
int GetStatus(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 's', kStatusActive);
}
int GetWindowId(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    const int32_t windowId = 0;
    return sd_bus_message_append_basic(reply, 'i', &windowId);
}
// False: a left click sends Activate (opens the flyout card); the right click shows the menu.
int GetItemIsMenu(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    const int32_t no = 0;
    return sd_bus_message_append_basic(reply, 'b', &no);
}
int GetMenu(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 'o', TrayService::kMenuPath);
}
int GetMenuVersion(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    const uint32_t version = kMenuVersion;
    return sd_bus_message_append_basic(reply, 'u', &version);
}
int GetTextDirection(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 's', kTextDirection);
}
int GetMenuStatus(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    return sd_bus_message_append_basic(reply, 's', kStatusNormal);
}
int GetIconThemePath(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*, sd_bus_error*) {
    int r = sd_bus_message_open_container(reply, 'a', "s");
    if (r < 0) return r;
    return sd_bus_message_close_container(reply);
}

const sd_bus_vtable kItemVtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Activate", "ii", "", TrayService::OnItemActivate, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("SecondaryActivate", "ii", "", TrayService::OnItemNoop, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("ContextMenu", "ii", "", TrayService::OnItemNoop, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Scroll", "is", "", TrayService::OnItemNoop, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("NewTitle", "", 0),
    SD_BUS_SIGNAL("NewIcon", "", 0),
    SD_BUS_SIGNAL("NewToolTip", "", 0),
    SD_BUS_SIGNAL("NewStatus", "s", 0),
    SD_BUS_PROPERTY("Category", "s", GetCategory, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Id", "s", GetItemId, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Title", "s", GetTitle, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Status", "s", GetStatus, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("WindowId", "i", GetWindowId, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("IconPixmap", "a(iiay)", TrayService::GetIconPixmap, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("ToolTip", "(sa(iiay)ss)", TrayService::GetToolTip, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("ItemIsMenu", "b", GetItemIsMenu, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Menu", "o", GetMenu, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_VTABLE_END
};

const sd_bus_vtable kMenuVtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_PROPERTY("Version", "u", GetMenuVersion, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("TextDirection", "s", GetTextDirection, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Status", "s", GetMenuStatus, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("IconThemePath", "as", GetIconThemePath, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_METHOD("GetLayout", "iias", "u(ia{sv}av)", TrayService::OnMenuGetLayout, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetGroupProperties", "aias", "a(ia{sv})", TrayService::OnMenuGetGroupProperties,
                  SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetProperty", "is", "v", TrayService::OnMenuGetProperty, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Event", "isvu", "", TrayService::OnMenuEvent, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("EventGroup", "a(isvu)", "ai", TrayService::OnMenuEventGroup, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("AboutToShow", "i", "b", TrayService::OnMenuAboutToShow, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("ItemsPropertiesUpdated", "a(ia{sv})a(ias)", 0),
    SD_BUS_SIGNAL("LayoutUpdated", "ui", 0),
    SD_BUS_SIGNAL("ItemActivationRequested", "iu", 0),
    SD_BUS_VTABLE_END
};

}  // namespace

int TrayService::GetIconPixmap(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply,
                               void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    return AppendPixmaps(reply, self->icons_);
}

int TrayService::GetToolTip(sd_bus*, const char*, const char*, const char*, sd_bus_message* reply, void*,
                            sd_bus_error*) {
    // Empty tooltip: the Plasma bubble stays hidden and only the Batto flyout card is shown on hover.
    int r = sd_bus_message_open_container(reply, 'r', "sa(iiay)ss");
    if (r < 0) return r;
    if (r = sd_bus_message_append(reply, "s", ""); r < 0) return r;  // icon name
    if (r = AppendPixmaps(reply, {}); r < 0) return r;                // no pixmap in the tooltip
    if (r = sd_bus_message_append(reply, "ss", "", ""); r < 0) return r;
    return sd_bus_message_close_container(reply);
}

std::string EscapeMenuLabel(std::string_view label) {
    std::string out;
    out.reserve(label.size());
    for (char c : label) {
        if (c == '_') out += '_';
        out += c;
    }
    return out;
}

TrayService::TrayService(Bus& session, TrayMenu& menu, std::function<bool()> autostartEnabled)
    : session_(session), menu_(menu), autostartEnabled_(std::move(autostartEnabled)) {}

TrayService::~TrayService() {
    for (sd_bus_slot* slot : slots_) sd_bus_slot_unref(slot);
}

bool TrayService::Start() {
    serviceName_ = std::string(kNamePrefix) + std::to_string(getpid()) + kNameSuffix;
    if (sd_bus_request_name(session_.Raw(), serviceName_.c_str(), 0) < 0) return false;

    sd_bus_slot* itemSlot = nullptr;
    if (sd_bus_add_object_vtable(session_.Raw(), &itemSlot, kItemPath, kItemInterface, kItemVtable, this) < 0) {
        return false;
    }
    slots_.push_back(itemSlot);

    sd_bus_slot* menuSlot = nullptr;
    if (sd_bus_add_object_vtable(session_.Raw(), &menuSlot, kMenuPath, kMenuInterface, kMenuVtable, this) < 0) {
        return false;
    }
    slots_.push_back(menuSlot);

    sd_bus_slot* watcherSlot = nullptr;
    if (sd_bus_match_signal(session_.Raw(), &watcherSlot, kBusService, kBusPath, kBusService,
                            kNameOwnerChangedMember, OnWatcherOwnerChanged, this) < 0) {
        return false;
    }
    slots_.push_back(watcherSlot);

    RebuildMenu();
    RegisterWithWatcher();
    return true;
}

void TrayService::RegisterWithWatcher() {
    sd_bus_slot* slot = nullptr;
    const int r = sd_bus_call_method_async(session_.Raw(), &slot, kWatcherService, kWatcherPath, kWatcherInterface,
                                           kRegisterMember, OnRegistered, this, "s", serviceName_.c_str());
    if (r < 0) return;  // watcher not reachable yet: NameOwnerChanged retries
    sd_bus_slot_set_floating(slot, 1);  // the bus keeps the call alive until its reply arrives
}

void TrayService::RebuildMenu() {
    root_ = menu_.Build(autostartEnabled_());
    ++revision_;
}

void TrayService::EmitLayoutUpdated() {
    sd_bus_emit_signal(session_.Raw(), kMenuPath, kMenuInterface, "LayoutUpdated", "ui", revision_, 0);
}

void TrayService::Update(const std::vector<IconPixmap>& icons, const std::string& tooltipText) {
    const bool iconChanged = !SamePixmaps(icons_, icons);
    const bool tipChanged = tooltipText_ != tooltipText;
    icons_ = icons;
    tooltipText_ = tooltipText;
    if (iconChanged) {
        sd_bus_emit_signal(session_.Raw(), kItemPath, kItemInterface, "NewIcon", "");
        sd_bus_emit_properties_changed(session_.Raw(), kItemPath, kItemInterface, "IconPixmap", nullptr);
    }
    if (tipChanged) {
        sd_bus_emit_signal(session_.Raw(), kItemPath, kItemInterface, "NewToolTip", "");
        sd_bus_emit_properties_changed(session_.Raw(), kItemPath, kItemInterface, "ToolTip", nullptr);
    }
}

int TrayService::OnItemActivate(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    int32_t x = 0;
    int32_t y = 0;
    if (sd_bus_message_read(m, "ii", &x, &y) < 0) return -EINVAL;
    // The click position is the icon's position: the flyout learns where the icon is from it.
    if (self->onActivate_) self->onActivate_(x, y);
    return ReplyEmpty(m);
}

int TrayService::OnItemNoop(sd_bus_message* m, void*, sd_bus_error*) {
    return ReplyEmpty(m);
}

int TrayService::OnMenuGetLayout(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    int32_t parentId = kRootId;
    int32_t depth = kUnlimitedDepth;
    if (sd_bus_message_read(m, "ii", &parentId, &depth) < 0) return -EINVAL;

    const MenuItem* node = FindItem(self->root_, parentId);
    if (!node) node = &self->root_;

    sd_bus_message* reply = nullptr;
    if (int r = sd_bus_message_new_method_return(m, &reply); r < 0) return r;
    const uint32_t revision = self->revision_;
    int r = sd_bus_message_append_basic(reply, 'u', &revision);
    if (r >= 0) r = AppendItem(reply, *node, depth);
    if (r >= 0) r = sd_bus_send(nullptr, reply, nullptr);
    sd_bus_message_unref(reply);
    return r < 0 ? r : 1;
}

int TrayService::OnMenuGetGroupProperties(sd_bus_message* m, void*, sd_bus_error*) {
    // Every property travels in GetLayout, so the group form is answered with an empty array.
    return ReplyEmptyArray(m, "(ia{sv})");
}

int TrayService::OnMenuGetProperty(sd_bus_message*, void*, sd_bus_error* error) {
    return sd_bus_error_set_const(error, kUnknownPropertyError, "dbusmenu property not exported");
}

int TrayService::OnMenuEvent(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    int32_t id = 0;
    if (ReadClick(m, id)) {
        self->menu_.Activate(id);
        self->RebuildMenu();
        self->EmitLayoutUpdated();
    }
    return ReplyEmpty(m);
}

int TrayService::OnMenuEventGroup(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    if (sd_bus_message_enter_container(m, 'a', "(isvu)") < 0) return -EINVAL;
    bool clicked = false;
    for (;;) {
        const int entered = sd_bus_message_enter_container(m, 'r', "isvu");
        if (entered < 0) return -EINVAL;
        if (entered == 0) break;
        int32_t id = 0;
        if (ReadClick(m, id)) {
            self->menu_.Activate(id);
            clicked = true;
        }
        if (sd_bus_message_exit_container(m) < 0) return -EINVAL;
    }
    if (sd_bus_message_exit_container(m) < 0) return -EINVAL;
    if (clicked) {
        self->RebuildMenu();
        self->EmitLayoutUpdated();
    }
    return ReplyEmptyArray(m, "i");
}

int TrayService::OnMenuAboutToShow(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    int32_t id = kRootId;
    if (sd_bus_message_read(m, "i", &id) < 0) return -EINVAL;

    // The root opens every time the menu does: rebuild it so the state is current, then ask the host to refresh.
    const bool refresh = id == kRootId;
    if (refresh) self->RebuildMenu();
    return sd_bus_reply_method_return(m, "b", refresh ? 1 : 0);
}

int TrayService::OnRegistered(sd_bus_message* m, void*, sd_bus_error*) {
    // A failed registration is retried when the watcher appears (OnWatcherOwnerChanged).
    static_cast<void>(sd_bus_message_is_method_error(m, nullptr));
    return 0;
}

int TrayService::OnWatcherOwnerChanged(sd_bus_message* m, void* userdata, sd_bus_error*) {
    auto* self = static_cast<TrayService*>(userdata);
    const char* name = nullptr;
    const char* oldOwner = nullptr;
    const char* newOwner = nullptr;
    if (sd_bus_message_read(m, "sss", &name, &oldOwner, &newOwner) < 0) return 0;
    if (std::string_view(name) == kWatcherService && std::string_view(newOwner).size() > 0) {
        self->RegisterWithWatcher();
    }
    return 0;
}

}  // namespace batto::lx
