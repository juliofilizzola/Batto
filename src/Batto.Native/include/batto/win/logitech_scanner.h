#pragma once
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace batto::win {

struct LogitechSlot {
    std::string id;    // "logitech:<receiver pid>:<slot>"
    std::string name;
};

// Finds Logitech devices behind a receiver and reads their battery over HID++ 2.0 (SetupAPI + hid.dll).
// Port of LogitechDeviceScanner (C#). Each call opens the receiver only while it talks to it, so
// Logi Options+ keeps working. All I/O is serialised with one mutex. Call from a worker thread.
class LogitechScanner {
public:
    std::vector<LogitechSlot> Discover();
    std::optional<int> ReadBattery(const std::string& id);

    static bool IsLogitechId(const std::string& id);

private:
    struct SlotInfo {
        int receiverPid;
        unsigned char index;
        std::string name;
        std::optional<unsigned char> batteryFeature;
    };

    std::mutex io_;
    std::map<std::string, SlotInfo> slots_;
    std::map<int, std::wstring> workingPathByReceiver_;
    std::chrono::steady_clock::time_point lastFullScan_{};
    bool scannedOnce_ = false;
};

}  // namespace batto::win
