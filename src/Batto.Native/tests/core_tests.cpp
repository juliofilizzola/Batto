#include <array>
#include <chrono>
#include <climits>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "batto/battery.h"
#include "batto/device_classifier.h"
#include "batto/hidpp.h"
#include "batto/json.h"
#include "batto/presence.h"
#include "batto/settings.h"
#include "check.h"

using namespace batto;

namespace {

void TestBatteryBands() {
    CHECK(GetFaixa(std::nullopt) == BatteryFaixa::Unknown);
    CHECK(GetFaixa(-1) == BatteryFaixa::Unknown);
    CHECK(GetFaixa(0) == BatteryFaixa::Critical);
    CHECK(GetFaixa(19) == BatteryFaixa::Critical);
    CHECK(GetFaixa(20) == BatteryFaixa::Low);
    CHECK(GetFaixa(39) == BatteryFaixa::Low);
    CHECK(GetFaixa(40) == BatteryFaixa::Medium);
    CHECK(GetFaixa(79) == BatteryFaixa::Medium);
    CHECK(GetFaixa(80) == BatteryFaixa::High);
    CHECK(GetFaixa(100) == BatteryFaixa::High);
}

void TestClassifier() {
    CHECK(ClassifyDeviceType("Sony WH-1000XM4") == DeviceType::Headphones);
    CHECK(ClassifyDeviceType("JBL Flip 5") == DeviceType::Speaker);
    CHECK(ClassifyDeviceType("Logitech MX Master 3") == DeviceType::Mouse);
    CHECK(ClassifyDeviceType("Logitech K380") == DeviceType::Keyboard);
    CHECK(ClassifyDeviceType("Xbox Wireless Controller") == DeviceType::Gamepad);
    CHECK(ClassifyDeviceType("Surface Pen") == DeviceType::Pen);
    CHECK(ClassifyDeviceType("Apple Pencil") == DeviceType::Pen);
    CHECK(ClassifyDeviceType("Pen") == DeviceType::Pen);
    CHECK(ClassifyDeviceType("Shokz OpenRun Pro") != DeviceType::Pen);  // "pen" inside "OpenRun" is not a pen
    CHECK(ClassifyDeviceType("MOUSE G502") == DeviceType::Mouse);  // ASCII case-insensitive
    CHECK(ClassifyDeviceType("Dispositivo qualquer") == DeviceType::Generic);
}

void TestHidppRequestAndReplies() {
    const std::array<uint8_t, 2> params{0xAB, 0xCD};
    auto req = hidpp::BuildRequest(0x02, 0x05, 0x01, params);
    CHECK(req[0] == 0x11 && req[1] == 0x02 && req[2] == 0x05);
    CHECK(req[3] == 0x11);  // function 1 in the high nibble, software id 1 in the low nibble
    CHECK(req[4] == 0xAB && req[5] == 0xCD && req[6] == 0x00);

    std::array<uint8_t, 20> reply{};
    reply[0] = 0x11; reply[1] = 0x02; reply[2] = 0x05; reply[3] = 0x11; reply[4] = 75;
    CHECK(hidpp::IsReplyFor(reply, 0x02, 0x05, 0x01));
    CHECK(!hidpp::IsReplyFor(reply, 0x03, 0x05, 0x01));
    CHECK(hidpp::ParseBatteryPercent(reply) == 75);

    reply[4] = 101;
    CHECK(!hidpp::ParseBatteryPercent(reply).has_value());

    std::array<uint8_t, 20> error{};
    error[0] = 0x11; error[1] = 0x02; error[2] = 0xFF; error[3] = 0x05; error[4] = 0x11;
    CHECK(hidpp::IsError(error));
    CHECK(!hidpp::ParseBatteryPercent(error).has_value());
    CHECK(!hidpp::ParseFeatureIndex(error).has_value());
}

void TestPresenceGrace() {
    using clock = std::chrono::steady_clock;
    auto now = clock::now();
    CHECK(IsConsideredConnected(true, std::nullopt, now));
    CHECK(IsConsideredConnected(false, now - std::chrono::minutes(4), now));
    CHECK(!IsConsideredConnected(false, now - std::chrono::minutes(6), now));
    CHECK(!IsConsideredConnected(false, std::nullopt, now));
}

}  // namespace

void TestSettingsPathFromEnv() {
    CHECK(SettingsStore::PathFromEnv("/cfg", "/home/u") == "/cfg/Batto/settings.json");
    CHECK(SettingsStore::PathFromEnv("", "/home/u") == "/home/u/.config/Batto/settings.json");
    CHECK(SettingsStore::PathFromEnv("", "") == "./Batto/settings.json");
}

void TestSettingsOutOfRangeNumbers() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "batto-settings-range";
    std::error_code ec;
    fs::create_directories(folder, ec);
    const std::string path = (folder / "settings.json").string();
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << R"({"MaxTrayIcons": 1e300, "RefreshIntervalSeconds": -1e300})";
    }
    SettingsStore store(path);
    CHECK(store.Settings().maxTrayIcons == INT_MAX);
    CHECK(store.Settings().refreshIntervalSeconds == INT_MIN);
}

// Emoji arrive as two \u escapes (a surrogate pair), as the earlier C# version wrote them.
void TestJsonSurrogatePairs() {
    auto headphones = json::Parse(R"("\ud83c\udfa7 Fone")");
    CHECK(headphones && std::get<std::string>(headphones->data) == "\xF0\x9F\x8E\xA7 Fone");
    auto lone = json::Parse(R"("a\ud83cb")");  // half a pair: replaced, never written as broken UTF-8
    CHECK(lone && std::get<std::string>(lone->data) == "a\xEF\xBF\xBD" "b");
    auto unpaired = json::Parse(R"("\ud83c\u0041")");  // a high surrogate followed by a normal escape
    CHECK(unpaired && std::get<std::string>(unpaired->data) == "\xEF\xBF\xBD" "A");
}

void TestJsonRejectsBrokenInput() {
    CHECK(!json::Parse(R"({"Theme":)").has_value());          // truncated object
    CHECK(!json::Parse(R"({"a": "\x"})").has_value());       // unknown escape
    CHECK(!json::Parse(R"({} trailing)").has_value());        // garbage after the value
    CHECK(!json::Parse(std::string(100, '[') + std::string(100, ']')).has_value());  // too deep
    CHECK(json::Parse(R"({"a": [1, "b", null, true]})").has_value());
}

void TestBrokenSettingsFileLoadsDefaults() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "batto-settings-broken";
    std::error_code ec;
    fs::create_directories(folder, ec);
    const std::string path = (folder / "settings.json").string();
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << R"({"Theme": "dark", "MaxTrayIcons": )";  // cut in the middle
    }
    SettingsStore store(path);
    CHECK(store.Settings().theme == AppSettings{}.theme);
    CHECK(store.Settings().maxTrayIcons == AppSettings{}.maxTrayIcons);

    // The broken file survives the next save, so the user can fix it by hand.
    CHECK(store.Save());
    std::ifstream kept(path + ".bad", std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(kept)), std::istreambuf_iterator<char>());
    CHECK(text == R"({"Theme": "dark", "MaxTrayIcons": )");
    fs::remove(path + ".bad", ec);
}

// When the broken file cannot be moved aside, nothing is saved over it.
void TestBrokenSettingsFileKeptWhenRenameFails() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "batto-settings-broken-kept";
    std::error_code ec;
    fs::remove_all(folder, ec);
    const std::string path = (folder / "settings.json").string();
    fs::create_directories(path + ".bad/blocker", ec);  // a non-empty folder takes the backup name
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out << "not json";
    }
    SettingsStore store(path);
    CHECK(!store.Save());
    std::ifstream kept(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(kept)), std::istreambuf_iterator<char>());
    CHECK(text == "not json");
    kept.close();
    fs::remove_all(folder, ec);
}

void TestTrayAnchorRoundTrip() {
    namespace fs = std::filesystem;
    const fs::path folder = fs::temp_directory_path() / "batto-settings-anchor";
    std::error_code ec;
    fs::create_directories(folder, ec);
    const std::string path = (folder / "settings.json").string();
    CHECK(AppSettings{}.trayAnchors.empty());  // never clicked
    {
        SettingsStore store(path);
        store.Mutable().trayAnchors["1920x1080"] = TrayAnchor{1474, 1060};
        store.Mutable().trayAnchors["1242x698"] = TrayAnchor{950, 670};
        CHECK(store.Save());
    }
    SettingsStore reloaded(path);
    const auto& anchors = reloaded.Settings().trayAnchors;
    CHECK(anchors.size() == 2);
    CHECK(anchors.count("1920x1080") && anchors.at("1920x1080").x == 1474 && anchors.at("1920x1080").y == 1060);
    CHECK(anchors.count("1242x698") && anchors.at("1242x698").x == 950 && anchors.at("1242x698").y == 670);
}

void RunCoreTests() {
    TestBatteryBands();
    TestClassifier();
    TestHidppRequestAndReplies();
    TestPresenceGrace();
    TestSettingsPathFromEnv();
    TestSettingsOutOfRangeNumbers();
    TestJsonRejectsBrokenInput();
    TestJsonSurrogatePairs();
    TestBrokenSettingsFileLoadsDefaults();
    TestBrokenSettingsFileKeptWhenRenameFails();
    TestTrayAnchorRoundTrip();
}
