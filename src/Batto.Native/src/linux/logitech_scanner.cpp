#include "batto/linux/logitech_scanner.h"

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <span>
#include <string_view>
#include <vector>

#include "batto/hidpp.h"

namespace batto::lx {
namespace fs = std::filesystem;
namespace {

constexpr auto kFullScanInterval = std::chrono::seconds(60);
constexpr auto kReplyTimeout = std::chrono::milliseconds(800);
constexpr size_t kMinReplyLength = 7;
constexpr uint8_t kSlotIndexes[] = {1, 2, 3, 4, 5, 6};
constexpr std::string_view kIdPrefix = "logitech:";
constexpr std::string_view kSysClassHidraw = "/sys/class/hidraw";
constexpr std::string_view kDevDirectory = "/dev/";
constexpr std::string_view kHidIdKey = "HID_ID=";
constexpr std::string_view kDefaultDeviceName = "Dispositivo Logitech";
constexpr int kHexBase = 16;
constexpr size_t kHidFieldDigits = 8;
// HID_ID bus field: USB for receivers, Bluetooth for devices that BlueZ already reports (see ListLogitechHidraw).
constexpr uint16_t kBusUsb = 0x0003;

std::optional<uint32_t> ParseHex(std::string_view text) {
    if (text.empty() || text.size() > kHidFieldDigits) return std::nullopt;
    uint32_t value = 0;
    for (char c : text) {
        int digit = 0;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return std::nullopt;
        value = value * kHexBase + static_cast<uint32_t>(digit);
    }
    return value;
}

// HID_ID line of a uevent file, without the key. nullopt when the file or the line is missing.
std::optional<HidIdentity> ReadHidId(const fs::path& ueventPath) {
    std::ifstream in(ueventPath);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind(kHidIdKey, 0) == 0) return ParseHidId(std::string_view(line).substr(kHidIdKey.size()));
    }
    return std::nullopt;
}

std::string SlotId(int pid, uint8_t index) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%s%04X:%u", kIdPrefix.data(), pid, index);
    return buffer;
}

std::optional<uint16_t> ProductOfNode(const std::string& devPath) {
    fs::path name = fs::path(devPath).filename();
    auto id = ReadHidId(fs::path(kSysClassHidraw) / name / "device" / "uevent");
    if (!id) return std::nullopt;
    return id->product;
}

// One open /dev/hidrawN. Requests are written and replies read with a deadline, as the Windows overlapped I/O does.
class HidrawDevice {
public:
    explicit HidrawDevice(const std::string& path) : fd_(open(path.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC)) {}
    ~HidrawDevice() {
        if (fd_ >= 0) close(fd_);
    }
    HidrawDevice(const HidrawDevice&) = delete;
    HidrawDevice& operator=(const HidrawDevice&) = delete;

    bool IsOpen() const { return fd_ >= 0; }

    // Sends one HID++ request and returns the matching reply, or nullopt on timeout or I/O error.
    std::optional<hidpp::Report> Request(uint8_t deviceIndex, uint8_t featureIndex, uint8_t function,
                                         std::span<const uint8_t> params = {}) {
        const hidpp::Report request = hidpp::BuildRequest(deviceIndex, featureIndex, function, params);
        if (write(fd_, request.data(), request.size()) != static_cast<ssize_t>(request.size())) return std::nullopt;

        const auto deadline = std::chrono::steady_clock::now() + kReplyTimeout;
        for (;;) {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                deadline - std::chrono::steady_clock::now());
            if (left.count() <= 0) return std::nullopt;

            pollfd waiting{fd_, POLLIN, 0};
            if (poll(&waiting, 1, static_cast<int>(left.count())) <= 0) return std::nullopt;

            hidpp::Report buffer{};
            const ssize_t length = read(fd_, buffer.data(), buffer.size());
            if (length <= 0) return std::nullopt;  // end of file or error: the device is gone
            if (length < static_cast<ssize_t>(kMinReplyLength)) continue;
            const std::span<const uint8_t> received(buffer.data(), static_cast<size_t>(length));
            if (hidpp::IsReplyFor(received, deviceIndex, featureIndex, function)) return buffer;
        }
    }

private:
    int fd_ = -1;
};

std::optional<uint8_t> LookupFeature(HidrawDevice& hid, uint8_t deviceIndex, uint16_t featureId) {
    const std::array<uint8_t, 2> params{static_cast<uint8_t>(featureId >> 8), static_cast<uint8_t>(featureId & 0xFF)};
    auto reply = hid.Request(deviceIndex, hidpp::kRootFeatureIndex, hidpp::kRootGetFeatureFunction, params);
    if (!reply) return std::nullopt;
    return hidpp::ParseFeatureIndex(*reply);
}

bool AnySlotAnswers(HidrawDevice& hid) {
    for (uint8_t index : kSlotIndexes) {
        if (LookupFeature(hid, index, hidpp::kFeatureUnifiedBattery)) return true;
    }
    return false;
}

std::optional<std::string> ReadDeviceName(HidrawDevice& hid, uint8_t deviceIndex) {
    auto nameFeature = LookupFeature(hid, deviceIndex, hidpp::kFeatureDeviceName);
    if (!nameFeature) return std::nullopt;

    auto countReply = hid.Request(deviceIndex, *nameFeature, hidpp::kNameGetCountFunction);
    if (!countReply) return std::nullopt;
    const int length = hidpp::ParseNameLength(*countReply);
    if (length <= 0) return std::nullopt;

    std::string name;
    while (static_cast<int>(name.size()) < length) {
        const std::array<uint8_t, 1> params{static_cast<uint8_t>(name.size())};
        auto chunk = hid.Request(deviceIndex, *nameFeature, hidpp::kNameGetCharFunction, params);
        if (!chunk) break;
        std::string part = hidpp::ParseNameChunk(*chunk);
        if (part.empty()) break;
        name += part;
    }
    if (name.empty()) return std::nullopt;
    return name.substr(0, std::min(name.size(), static_cast<size_t>(length)));
}

// Opens the receiver with this PID. The node that answered last time is tried first; the list is scanned only when it fails.
std::unique_ptr<HidrawDevice> OpenReceiver(int pid, std::map<int, std::string>& workingPaths) {
    if (auto known = workingPaths.find(pid); known != workingPaths.end()) {
        auto hid = std::make_unique<HidrawDevice>(known->second);
        if (hid->IsOpen() && ProductOfNode(known->second) == pid) return hid;
    }

    for (const auto& node : ListLogitechHidraw(std::string(kSysClassHidraw))) {
        if (node.product != pid) continue;
        auto hid = std::make_unique<HidrawDevice>(node.devPath);
        if (!hid->IsOpen()) continue;  // no permission (udev rule missing) or node gone: skip silently
        if (AnySlotAnswers(*hid)) {
            workingPaths[pid] = node.devPath;  // remember the node that answered
            return hid;
        }
    }
    return nullptr;
}

}  // namespace

std::optional<HidIdentity> ParseHidId(std::string_view value) {
    const auto first = value.find(':');
    if (first == std::string_view::npos) return std::nullopt;
    const auto second = value.find(':', first + 1);
    if (second == std::string_view::npos) return std::nullopt;

    const auto bus = ParseHex(value.substr(0, first));
    const auto vendor = ParseHex(value.substr(first + 1, second - first - 1));
    const auto product = ParseHex(value.substr(second + 1));
    if (!bus || !vendor || !product) return std::nullopt;

    HidIdentity identity;
    identity.bus = static_cast<uint16_t>(*bus);
    identity.vendor = static_cast<uint16_t>(*vendor);
    identity.product = static_cast<uint16_t>(*product);
    return identity;
}

std::vector<HidrawNode> ListLogitechHidraw(const std::string& sysClassHidraw) {
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(sysClassHidraw, ec), end; !ec && it != end; it.increment(ec)) {
        std::string name = it->path().filename().string();
        if (name.rfind("hidraw", 0) == 0) names.push_back(std::move(name));
    }
    std::sort(names.begin(), names.end());

    std::vector<HidrawNode> nodes;
    for (const auto& name : names) {
        auto id = ReadHidId(fs::path(sysClassHidraw) / name / "device" / "uevent");
        if (!id || id->vendor != hidpp::kVendorId || id->bus != kBusUsb) continue;
        nodes.push_back(HidrawNode{std::string(kDevDirectory) + name, id->product});
    }
    return nodes;
}

bool LogitechScanner::IsLogitechId(const std::string& id) {
    return id.rfind(kIdPrefix, 0) == 0;
}

std::vector<LogitechSlot> LogitechScanner::Discover() {
    std::lock_guard lock(io_);
    const auto now = std::chrono::steady_clock::now();
    const bool fullScan = !scannedOnce_ || (now - lastFullScan_) >= kFullScanInterval;

    if (fullScan) {
        std::set<int> pids;
        for (const auto& node : ListLogitechHidraw(std::string(kSysClassHidraw))) pids.insert(node.product);

        for (int pid : pids) {
            if (stop_) break;
            auto session = OpenReceiver(pid, workingPathByReceiver_);
            if (!session) continue;

            for (uint8_t index : kSlotIndexes) {
                if (stop_) break;
                const std::string id = SlotId(pid, index);
                if (slots_.count(id)) continue;

                auto batteryFeature = LookupFeature(*session, index, hidpp::kFeatureUnifiedBattery);
                if (!batteryFeature) continue;

                std::string name = ReadDeviceName(*session, index).value_or(std::string(kDefaultDeviceName));
                slots_[id] = SlotInfo{pid, index, name, batteryFeature};
            }
        }
        // Slots of receivers that are no longer plugged in are forgotten, so the map does not grow forever.
        for (auto it = slots_.begin(); it != slots_.end();) {
            it = pids.count(it->second.receiverPid) ? std::next(it) : slots_.erase(it);
        }
        lastFullScan_ = now;
        scannedOnce_ = true;
    }

    std::vector<LogitechSlot> out;
    for (const auto& [id, info] : slots_) out.push_back(LogitechSlot{id, info.name});
    return out;
}

std::optional<int> LogitechScanner::ReadBattery(const std::string& id) {
    if (stop_) return std::nullopt;
    std::lock_guard lock(io_);
    auto it = slots_.find(id);
    if (it == slots_.end()) return std::nullopt;

    auto session = OpenReceiver(it->second.receiverPid, workingPathByReceiver_);
    if (!session) return std::nullopt;

    auto batteryFeature = it->second.batteryFeature;
    if (!batteryFeature) batteryFeature = LookupFeature(*session, it->second.index, hidpp::kFeatureUnifiedBattery);
    if (!batteryFeature) return std::nullopt;
    it->second.batteryFeature = batteryFeature;

    auto reply = session->Request(it->second.index, *batteryFeature, hidpp::kBatteryGetStatusFunction);
    if (!reply) return std::nullopt;
    return hidpp::ParseBatteryPercent(*reply);
}

}  // namespace batto::lx
