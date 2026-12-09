#include <optional>
#include <string>
#include <vector>

#include "batto/device_classifier.h"
#include "batto/linux/bluez_model.h"
#include "check.h"

using namespace batto;
using namespace batto::lx;

namespace {

constexpr char kPath[] = "/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF";
constexpr char kAddress[] = "AA:BB:CC:DD:EE:FF";
constexpr char kDeviceIface[] = "org.bluez.Device1";
constexpr char kBatteryIface[] = "org.bluez.Battery1";

PropMap DeviceProps(const std::string& address, const std::string& alias, bool paired, bool connected,
                    const std::string& icon = "") {
    PropMap p;
    p["Address"] = address;
    p["Alias"] = alias;
    p["Paired"] = paired;
    p["Connected"] = connected;
    if (!icon.empty()) p["Icon"] = icon;
    return p;
}

PropMap BatteryProps(uint8_t percentage) {
    PropMap p;
    p["Percentage"] = percentage;
    return p;
}

void TestIds() {
    CHECK(DeviceIdFor("aa:bb:cc:dd:ee:ff") == "bluez:AA:BB:CC:DD:EE:FF");
    CHECK(AddressFromId("bluez:AA:BB:CC:DD:EE:FF") == std::optional<std::string>("AA:BB:CC:DD:EE:FF"));
    CHECK(!AddressFromId("logitech:C52B:1").has_value());
}

void TestIconMapping() {
    CHECK(MapBluezIcon("audio-headset") == DeviceType::Headset);
    CHECK(MapBluezIcon("audio-headphones") == DeviceType::Headphones);
    CHECK(MapBluezIcon("audio-card") == DeviceType::Speaker);
    CHECK(MapBluezIcon("audio-speakers") == DeviceType::Speaker);
    CHECK(MapBluezIcon("input-mouse") == DeviceType::Mouse);
    CHECK(MapBluezIcon("input-keyboard") == DeviceType::Keyboard);
    CHECK(MapBluezIcon("input-gaming") == DeviceType::Gamepad);
    CHECK(MapBluezIcon("input-tablet") == DeviceType::Pen);
    CHECK(MapBluezIcon("phone") == DeviceType::Phone);
    CHECK(!MapBluezIcon("foo").has_value());
}

void TestAddedAndBattery() {
    BluezRegistry registry;
    std::vector<BluezSnapshot> seen;
    registry.OnChanged([&](const BluezSnapshot& s) { seen.push_back(s); });

    std::map<std::string, PropMap> interfaces;
    interfaces[kDeviceIface] = DeviceProps(kAddress, "Fone XM5", true, true, "audio-headset");
    interfaces[kBatteryIface] = BatteryProps(57);
    registry.InterfacesAdded(kPath, interfaces);

    CHECK(!seen.empty());
    CHECK(seen.back().batteryLevel == std::optional<int>(57));
    CHECK(seen.back().name == "Fone XM5");
    CHECK(seen.back().icon == std::optional<std::string>("audio-headset"));
    CHECK(registry.BatteryLevelFor(kAddress) == std::optional<int>(57));
}

void TestNameFallback() {
    BluezRegistry registry;
    std::vector<BluezSnapshot> seen;
    registry.OnChanged([&](const BluezSnapshot& s) { seen.push_back(s); });

    PropMap withName;
    withName["Address"] = std::string("11:22:33:44:55:66");
    withName["Name"] = std::string("Mouse MX");
    withName["Paired"] = true;
    withName["Connected"] = false;
    registry.InterfacesAdded("/p/named", {{kDeviceIface, withName}});
    CHECK(seen.back().name == "Mouse MX");

    PropMap addressOnly;
    addressOnly["Address"] = std::string("66:55:44:33:22:11");
    addressOnly["Paired"] = true;
    addressOnly["Connected"] = false;
    registry.InterfacesAdded("/p/bare", {{kDeviceIface, addressOnly}});
    CHECK(seen.back().name == "66:55:44:33:22:11");
}

void TestPropertyChangesAndBatteryRemoval() {
    BluezRegistry registry;
    std::vector<BluezSnapshot> seen;
    registry.OnChanged([&](const BluezSnapshot& s) { seen.push_back(s); });
    registry.InterfacesAdded(kPath, {{kDeviceIface, DeviceProps(kAddress, "Fone", true, true)},
                                     {kBatteryIface, BatteryProps(57)}});

    registry.PropertiesChanged(kPath, kBatteryIface, BatteryProps(56), {});
    CHECK(seen.back().batteryLevel == std::optional<int>(56));
    CHECK(registry.BatteryLevelFor(kAddress) == std::optional<int>(56));

    registry.InterfacesRemoved(kPath, {kBatteryIface});
    CHECK(!seen.back().batteryLevel.has_value());
    CHECK(!registry.BatteryLevelFor(kAddress).has_value());
}

void TestDeviceRemoval() {
    BluezRegistry registry;
    std::vector<std::string> removed;
    registry.OnRemoved([&](const std::string& path) { removed.push_back(path); });
    registry.InterfacesAdded(kPath, {{kDeviceIface, DeviceProps(kAddress, "Fone", true, true)}});

    registry.InterfacesRemoved(kPath, {kDeviceIface});
    CHECK(removed == std::vector<std::string>{kPath});
}

void TestClearRemovesEverything() {
    BluezRegistry registry;
    std::vector<std::string> removed;
    registry.OnRemoved([&](const std::string& path) { removed.push_back(path); });
    registry.InterfacesAdded(kPath, {{kDeviceIface, DeviceProps(kAddress, "Fone", true, true)},
                                     {kBatteryIface, BatteryProps(40)}});

    registry.Clear();
    CHECK(removed == std::vector<std::string>{kPath});
    CHECK(!registry.BatteryLevelFor(kAddress).has_value());
}

void TestToDeviceInfo() {
    BluezSnapshot s;
    s.path = kPath;
    s.address = kAddress;
    s.name = "Logitech MX Master";
    s.connected = true;

    CHECK(!ToDeviceInfo(s).has_value());  // not paired

    s.paired = true;
    auto byName = ToDeviceInfo(s);
    CHECK(byName.has_value());
    CHECK(byName->id == "bluez:AA:BB:CC:DD:EE:FF");
    CHECK(byName->isConnected);
    CHECK(byName->type == ClassifyDeviceType("Logitech MX Master"));

    s.icon = "audio-headset";
    CHECK(ToDeviceInfo(s)->type == DeviceType::Headset);
}

}  // namespace

void RunBluezModelTests() {
    TestIds();
    TestIconMapping();
    TestAddedAndBattery();
    TestNameFallback();
    TestPropertyChangesAndBatteryRemoval();
    TestDeviceRemoval();
    TestClearRemovesEverything();
    TestToDeviceInfo();
}
