#include <optional>
#include <string>
#include <vector>

#include "batto/battery.h"
#include "batto/linux/flyout_model.h"
#include "check.h"

using namespace batto;
using namespace batto::lx;

namespace {

DeviceInfo Device(const std::string& id, const std::string& name, bool connected, std::optional<int> level) {
    DeviceInfo d;
    d.id = id;
    d.name = name;
    d.isConnected = connected;
    d.batteryLevel = level;
    d.type = DeviceType::Mouse;
    return d;
}

void TestEmpty() {
    CHECK(BuildFlyoutRows({}).empty());
}

void TestConnectedRowWithBattery() {
    DeviceInfo mouse = Device("bluez:AA", "X11mouse2", true, 76);
    auto rows = BuildFlyoutRows({&mouse});
    CHECK(rows.size() == 1);
    if (rows.size() != 1) return;
    CHECK(rows[0].id == "bluez:AA");
    CHECK(rows[0].name == "X11mouse2");
    CHECK(rows[0].statusText == "Conectado");
    CHECK(rows[0].level == std::optional<int>(76));
    CHECK(rows[0].colorHex == std::string(GetHexColor(GetFaixa(76))));
    CHECK(rows[0].type == DeviceType::Mouse);
}

void TestDisconnectedAreSkipped() {
    DeviceInfo on = Device("bluez:AA", "AK820", true, 94);
    DeviceInfo off = Device("bluez:BB", "QQ2", false, 100);
    auto rows = BuildFlyoutRows({&off, &on});
    CHECK(rows.size() == 1);
    if (rows.size() == 1) CHECK(rows[0].name == "AK820");
}

void TestNoBatteryUsesUnknownBand() {
    DeviceInfo d = Device("bluez:CC", "Mouse sem leitura", true, std::nullopt);
    auto rows = BuildFlyoutRows({&d});
    CHECK(rows.size() == 1);
    if (rows.size() != 1) return;
    CHECK(!rows[0].level.has_value());
    CHECK(rows[0].colorHex == std::string(GetHexColor(BatteryFaixa::Unknown)));
}

void TestOrderAndUnderscoreKept() {
    DeviceInfo a = Device("bluez:AA", "Fone_XM5", true, 50);
    DeviceInfo b = Device("bluez:BB", "Teclado", true, 10);
    auto rows = BuildFlyoutRows({&b, &a});
    CHECK(rows.size() == 2);
    if (rows.size() == 2) {
        CHECK(rows[0].name == "Teclado");
        CHECK(rows[1].name == "Fone_XM5");
    }
}

void TestJsonEscapesAndNullLevel() {
    FlyoutRow row;
    row.name = "Mouse \"MX\"";
    row.statusText = "Conectado";
    row.level = std::nullopt;
    row.colorHex = "#808080";
    row.type = DeviceType::Mouse;
    const std::string json = FlyoutRowsToJson({row});
    CHECK(json == "[{\"name\":\"Mouse \\\"MX\\\"\",\"status\":\"Conectado\",\"level\":null,"
                  "\"color\":\"#808080\",\"type\":\"mouse\"}]");
}

void TestJsonEmptyList() {
    CHECK(FlyoutRowsToJson({}) == "[]");
}

}  // namespace

void RunFlyoutModelTests() {
    TestEmpty();
    TestConnectedRowWithBattery();
    TestDisconnectedAreSkipped();
    TestNoBatteryUsesUnknownBand();
    TestOrderAndUnderscoreKept();
    TestJsonEscapesAndNullLevel();
    TestJsonEmptyList();
}
