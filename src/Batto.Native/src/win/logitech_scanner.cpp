#include "batto/win/logitech_scanner.h"

#include <windows.h>
#include <hidsdi.h>
#include <setupapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <set>

#include "batto/hidpp.h"

#pragma comment(lib, "hid.lib")
#pragma comment(lib, "setupapi.lib")

namespace batto::win {
namespace {

constexpr auto kFullScanInterval = std::chrono::seconds(60);
constexpr DWORD kReplyTimeoutMs = 800;
constexpr unsigned char kSlotIndexes[] = {1, 2, 3, 4, 5, 6};
constexpr char kIdPrefix[] = "logitech:";

using hidpp::Report;

// RAII for a HID handle opened with overlapped I/O, so reads can time out.
struct HidHandle {
    HANDLE handle = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    HIDP_CAPS caps{};

    HidHandle() = default;
    HidHandle(const HidHandle&) = delete;
    HidHandle& operator=(const HidHandle&) = delete;
    HidHandle(HidHandle&& o) noexcept { Take(o); }
    HidHandle& operator=(HidHandle&& o) noexcept {
        if (this != &o) { Close(); Take(o); }
        return *this;
    }
    ~HidHandle() { Close(); }
    bool IsOpen() const { return handle != INVALID_HANDLE_VALUE; }

private:
    void Take(HidHandle& o) {
        handle = o.handle; event = o.event; preparsed = o.preparsed; caps = o.caps;
        o.handle = INVALID_HANDLE_VALUE; o.event = nullptr; o.preparsed = nullptr;
    }
    void Close() {
        if (preparsed) HidD_FreePreparsedData(preparsed);
        if (event) CloseHandle(event);
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        preparsed = nullptr; event = nullptr; handle = INVALID_HANDLE_VALUE;
    }
public:
};

struct Candidate {
    std::wstring path;
    int pid = 0;
    USHORT outputLength = 0;
};

// Opens a HID path and reads its identity and report sizes. Returns false if it cannot be used.
bool OpenHid(const std::wstring& path, HidHandle& out, HIDD_ATTRIBUTES& attrs) {
    out.handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (!out.IsOpen()) return false;

    attrs.Size = sizeof(attrs);
    if (!HidD_GetAttributes(out.handle, &attrs) || attrs.VendorID != hidpp::kVendorId) return false;
    if (!HidD_GetPreparsedData(out.handle, &out.preparsed)) return false;
    if (HidP_GetCaps(out.preparsed, &out.caps) != HIDP_STATUS_SUCCESS) return false;
    out.event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return out.event != nullptr;
}

// Lists the HID interfaces of the Logitech vendor id that can carry long (20-byte) HID++ reports.
std::vector<Candidate> ListCandidates() {
    std::vector<Candidate> result;
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO info = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (info == INVALID_HANDLE_VALUE) return result;

    for (DWORD i = 0;; ++i) {
        SP_DEVICE_INTERFACE_DATA iface{};
        iface.cbSize = sizeof(iface);
        if (!SetupDiEnumDeviceInterfaces(info, nullptr, &hidGuid, i, &iface)) break;

        DWORD needed = 0;
        SetupDiGetDeviceInterfaceDetailW(info, &iface, nullptr, 0, &needed, nullptr);
        if (needed == 0) continue;

        auto buffer = std::make_unique<BYTE[]>(needed);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.get());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(info, &iface, detail, needed, nullptr, nullptr)) continue;

        HidHandle probe;
        HIDD_ATTRIBUTES attrs{};
        if (!OpenHid(detail->DevicePath, probe, attrs)) continue;
        if (probe.caps.OutputReportByteLength < hidpp::kLongReportLength) continue;
        result.push_back({detail->DevicePath, attrs.ProductID, probe.caps.OutputReportByteLength});
    }

    SetupDiDestroyDeviceInfoList(info);
    return result;
}

// Sends one request and waits for its reply, up to kReplyTimeoutMs. Empty on timeout or I/O error.
std::optional<Report> Request(HidHandle& hid, unsigned char deviceIndex, unsigned char featureIndex,
                              unsigned char function, std::initializer_list<unsigned char> params = {}) {
    std::vector<unsigned char> p(params);
    Report request = hidpp::BuildRequest(deviceIndex, featureIndex, function, p);

    OVERLAPPED ow{};
    ow.hEvent = hid.event;
    ResetEvent(hid.event);
    DWORD written = 0;
    if (!WriteFile(hid.handle, request.data(), static_cast<DWORD>(request.size()), &written, &ow)) {
        if (GetLastError() != ERROR_IO_PENDING) return std::nullopt;
        if (WaitForSingleObject(hid.event, kReplyTimeoutMs) != WAIT_OBJECT_0) {
            CancelIo(hid.handle);
            return std::nullopt;
        }
    }

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kReplyTimeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        Report buffer{};
        OVERLAPPED orr{};
        orr.hEvent = hid.event;
        ResetEvent(hid.event);
        DWORD read = 0;
        if (!ReadFile(hid.handle, buffer.data(), static_cast<DWORD>(buffer.size()), &read, &orr)) {
            if (GetLastError() != ERROR_IO_PENDING) return std::nullopt;
            auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now());
            if (left.count() <= 0 || WaitForSingleObject(hid.event, static_cast<DWORD>(left.count())) != WAIT_OBJECT_0) {
                CancelIo(hid.handle);
                return std::nullopt;
            }
            if (!GetOverlappedResult(hid.handle, &orr, &read, FALSE)) return std::nullopt;
        }
        if (read < 7) continue;
        if (hidpp::IsReplyFor(buffer, deviceIndex, featureIndex, function)) return buffer;
    }
    return std::nullopt;
}

std::optional<unsigned char> LookupFeature(HidHandle& hid, unsigned char deviceIndex, uint16_t featureId) {
    auto reply = Request(hid, deviceIndex, hidpp::kRootFeatureIndex, hidpp::kRootGetFeatureFunction,
                         {static_cast<unsigned char>(featureId >> 8), static_cast<unsigned char>(featureId & 0xFF)});
    if (!reply) return std::nullopt;
    return hidpp::ParseFeatureIndex(*reply);
}

bool AnySlotAnswers(HidHandle& hid) {
    for (unsigned char index : kSlotIndexes) {
        if (LookupFeature(hid, index, hidpp::kFeatureUnifiedBattery)) return true;
    }
    return false;
}

std::optional<std::string> ReadDeviceName(HidHandle& hid, unsigned char deviceIndex) {
    auto nameFeature = LookupFeature(hid, deviceIndex, hidpp::kFeatureDeviceName);
    if (!nameFeature) return std::nullopt;

    auto countReply = Request(hid, deviceIndex, *nameFeature, hidpp::kNameGetCountFunction);
    if (!countReply) return std::nullopt;
    int length = hidpp::ParseNameLength(*countReply);
    if (length <= 0) return std::nullopt;

    std::string name;
    while (static_cast<int>(name.size()) < length) {
        auto chunk = Request(hid, deviceIndex, *nameFeature, hidpp::kNameGetCharFunction,
                             {static_cast<unsigned char>(name.size())});
        if (!chunk) break;
        std::string part = hidpp::ParseNameChunk(*chunk);
        if (part.empty()) break;
        name += part;
    }
    if (name.empty()) return std::nullopt;
    return name.substr(0, std::min<size_t>(name.size(), static_cast<size_t>(length)));
}

// Opens the receiver with the given PID. The interface that answered last time is opened directly;
// all HID devices are listed only when that path is gone.
bool OpenReceiver(int pid, std::map<int, std::wstring>& workingPaths, HidHandle& out) {
    if (auto known = workingPaths.find(pid); known != workingPaths.end()) {
        HIDD_ATTRIBUTES attrs{};
        HidHandle hid;
        if (OpenHid(known->second, hid, attrs) && attrs.ProductID == pid) {
            out = std::move(hid);
            return true;
        }
    }

    for (const auto& c : ListCandidates()) {
        if (c.pid != pid) continue;
        HIDD_ATTRIBUTES attrs{};
        HidHandle hid;
        if (!OpenHid(c.path, hid, attrs)) continue;

        if (AnySlotAnswers(hid)) {
            workingPaths[pid] = c.path;  // remember the interface that answered
            out = std::move(hid);
            return true;
        }
    }
    return false;
}

}  // namespace

bool LogitechScanner::IsLogitechId(const std::string& id) {
    return id.rfind(kIdPrefix, 0) == 0;
}

std::vector<LogitechSlot> LogitechScanner::Discover() {
    std::lock_guard lock(io_);
    auto now = std::chrono::steady_clock::now();
    bool fullScan = !scannedOnce_ || (now - lastFullScan_) >= kFullScanInterval;

    if (fullScan) {
        std::set<int> pids;
        for (const auto& c : ListCandidates()) pids.insert(c.pid);

        for (int pid : pids) {
            HidHandle session;
            if (!OpenReceiver(pid, workingPathByReceiver_, session)) continue;

            for (unsigned char index : kSlotIndexes) {
                char idBuf[32];
                std::snprintf(idBuf, sizeof idBuf, "%s%04X:%u", kIdPrefix, pid, index);
                std::string id = idBuf;
                if (slots_.count(id)) continue;

                auto batteryFeature = LookupFeature(session, index, hidpp::kFeatureUnifiedBattery);
                if (!batteryFeature) continue;

                std::string name = ReadDeviceName(session, index).value_or("Dispositivo Logitech");
                slots_[id] = SlotInfo{pid, index, name, batteryFeature};
            }
        }
        // Slots of receivers that are no longer plugged in are forgotten, so the map does not grow forever
        // (same rule as the Linux scanner).
        for (auto it = slots_.begin(); it != slots_.end();) {
            it = pids.count(it->second.receiverPid) ? std::next(it) : slots_.erase(it);
        }
        lastFullScan_ = now;
        scannedOnce_ = true;
    }

    std::vector<LogitechSlot> out;
    for (const auto& [id, info] : slots_) out.push_back({id, info.name});
    return out;
}

std::optional<int> LogitechScanner::ReadBattery(const std::string& id) {
    std::lock_guard lock(io_);
    auto it = slots_.find(id);
    if (it == slots_.end()) return std::nullopt;

    HidHandle session;
    if (!OpenReceiver(it->second.receiverPid, workingPathByReceiver_, session)) return std::nullopt;

    auto batteryFeature = it->second.batteryFeature;
    if (!batteryFeature) batteryFeature = LookupFeature(session, it->second.index, hidpp::kFeatureUnifiedBattery);
    if (!batteryFeature) return std::nullopt;
    it->second.batteryFeature = batteryFeature;

    auto reply = Request(session, it->second.index, *batteryFeature, hidpp::kBatteryGetStatusFunction);
    if (!reply) return std::nullopt;
    return hidpp::ParseBatteryPercent(*reply);
}

}  // namespace batto::win
