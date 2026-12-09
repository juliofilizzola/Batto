#include <filesystem>
#include <fstream>
#include <string>

#include "batto/linux/logitech_scanner.h"
#include "check.h"

using namespace batto::lx;
namespace fs = std::filesystem;

namespace {

void WriteUevent(const fs::path& root, const std::string& node, const std::string& hidId) {
    fs::path device = root / node / "device";
    fs::create_directories(device);
    std::ofstream(device / "uevent") << "DRIVER=hid-generic\nHID_ID=" << hidId << "\nHID_NAME=test\n";
}

void TestParseHidId() {
    auto id = ParseHidId("0003:0000046D:0000C52B");
    CHECK(id.has_value());
    if (id) {
        CHECK(id->bus == 3);
        CHECK(id->vendor == 0x046D);
        CHECK(id->product == 0xC52B);
    }
    CHECK(ParseHidId("0003:0000046d:0000c52b").has_value());  // lower-case hex
    CHECK(!ParseHidId("lixo").has_value());
    CHECK(!ParseHidId("").has_value());
    CHECK(!ParseHidId("0003:046D").has_value());
}

void TestListLogitechHidraw() {
    fs::path root = fs::temp_directory_path() / "batto-test-hidraw";
    std::error_code ec;
    fs::remove_all(root, ec);
    WriteUevent(root, "hidraw0", "0003:0000046D:0000C52B");
    WriteUevent(root, "hidraw1", "0003:00001234:00005678");
    // Logitech mouse connected over Bluetooth: BlueZ already reports it, so it is not a receiver.
    WriteUevent(root, "hidraw2", "0005:0000046D:0000B034");

    auto nodes = ListLogitechHidraw(root.string());
    CHECK(nodes.size() == 1);
    if (nodes.size() == 1) {
        CHECK(nodes[0].devPath == "/dev/hidraw0");
        CHECK(nodes[0].product == 0xC52B);
    }
    CHECK(ListLogitechHidraw("/nonexistent-batto-sysfs").empty());
}

void TestIsLogitechId() {
    CHECK(LogitechScanner::IsLogitechId("logitech:C52B:1"));
    CHECK(!LogitechScanner::IsLogitechId("bluez:AA:BB:CC:DD:EE:FF"));
}

void TestUnknownSlotHasNoBattery() {
    LogitechScanner scanner;
    CHECK(!scanner.ReadBattery("logitech:C52B:1").has_value());
}

}  // namespace

void RunLogitechTests() {
    TestParseHidId();
    TestListLogitechHidraw();
    TestIsLogitechId();
    TestUnknownSlotHasNoBattery();
}
