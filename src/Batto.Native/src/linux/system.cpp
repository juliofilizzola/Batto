#include "batto/linux/system.h"

#include <unistd.h>

#include <fcntl.h>

#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

namespace batto::lx {
namespace fs = std::filesystem;
namespace {

constexpr std::string_view kEntryFileName = "batto.desktop";
constexpr std::string_view kMinimizedArgument = "--minimized";
constexpr std::string_view kCurrentFolder = ".";
constexpr size_t kPathBufferSize = 4096;
constexpr uintmax_t kCrashLogLimitBytes = 1024 * 1024;  // older entries are dropped once the log passes this size

// The Exec value sits inside double quotes: " \\ $ and ` need a backslash in front (desktop entry spec).
std::string EscapeExecPath(const std::string& path) {
    std::string out;
    out.reserve(path.size());
    for (char c : path) {
        if (c == '"' || c == '\\' || c == '$' || c == '`') out += '\\';
        out += c;
    }
    return out;
}

fs::path AutostartEntryPath(const std::string& configHome) {
    return fs::path(configHome) / "autostart" / kEntryFileName;
}

}  // namespace

std::string ResolveConfigHome(std::string_view xdgConfigHome, std::string_view home) {
    if (!xdgConfigHome.empty()) return std::string(xdgConfigHome);
    if (!home.empty()) return std::string(home) + "/.config";
    return std::string(kCurrentFolder);
}

std::string BuildAutostartEntry(const std::string& exePath) {
    return "[Desktop Entry]\n"
           "Type=Application\n"
           "Name=Batto\n"
           "Comment=Bateria de dispositivos Bluetooth na bandeja\n"
           "Exec=\"" + EscapeExecPath(exePath) + "\" " + std::string(kMinimizedArgument) + "\n"
           "Terminal=false\n"
           "X-GNOME-Autostart-enabled=true\n";
}

bool IsAutostartEnabled(const std::string& configHome) {
    std::error_code ec;
    return fs::exists(AutostartEntryPath(configHome), ec);
}

bool SetAutostart(bool enabled, const std::string& exePath, const std::string& configHome) {
    const fs::path entry = AutostartEntryPath(configHome);
    std::error_code ec;

    if (!enabled) {
        fs::remove(entry, ec);  // a missing file is not an error
        return !ec;
    }

    fs::create_directories(entry.parent_path(), ec);
    if (ec) return false;

    // Temp file, flush, then rename: a crash never leaves an empty or half-written entry.
    const fs::path temp = entry.string() + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << BuildAutostartEntry(exePath);
        out.flush();
        if (!out) return false;
    }
    const int fd = ::open(temp.c_str(), O_RDONLY);
    if (fd < 0) return false;
    const bool synced = ::fsync(fd) == 0;
    ::close(fd);
    if (!synced) return false;
    fs::rename(temp, entry, ec);
    return !ec;
}

std::string ExecutablePath() {
    std::vector<char> buffer(kPathBufferSize);
    const ssize_t length = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
    if (length <= 0) return {};
    return std::string(buffer.data(), static_cast<size_t>(length));
}

void LogCrash(const std::string& context, const std::string& detail, const std::string& configHome) {
    // None of these calls throw: error_code overloads, and ofstream reports failure through its state.
    const fs::path folder = fs::path(configHome) / "Batto";
    std::error_code ec;
    fs::create_directories(folder, ec);

    const fs::path logPath = folder / "crash.log";
    ec.clear();
    const auto size = fs::file_size(logPath, ec);
    const bool tooBig = !ec && size > kCrashLogLimitBytes;
    std::ofstream out(logPath, tooBig ? std::ios::trunc : std::ios::app);
    if (!out) return;

    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_r(&now, &local);
    char stamp[32];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &local);
    out << stamp << ' ' << context << ": " << detail << '\n';
}

}  // namespace batto::lx
