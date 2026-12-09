#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "batto/linux/system.h"
#include "check.h"

using namespace batto::lx;
namespace fs = std::filesystem;

namespace {

fs::path MakeTempDir(const std::string& name) {
    fs::path dir = fs::temp_directory_path() / ("batto-test-" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir;
}

std::string ReadAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

void TestConfigHome() {
    CHECK(ResolveConfigHome("/x", "/h") == "/x");
    CHECK(ResolveConfigHome("", "/h") == "/h/.config");
}

void TestAutostartEntry() {
    CHECK(BuildAutostartEntry("/usr/bin/batto") ==
          "[Desktop Entry]\n"
          "Type=Application\n"
          "Name=Batto\n"
          "Comment=Bateria de dispositivos Bluetooth na bandeja\n"
          "Exec=\"/usr/bin/batto\" --minimized\n"
          "Terminal=false\n"
          "X-GNOME-Autostart-enabled=true\n");
    // Spaces stay inside the quotes.
    CHECK(BuildAutostartEntry("/opt/my apps/batto").find("Exec=\"/opt/my apps/batto\" --minimized") !=
          std::string::npos);
    // Quotes and backslashes are escaped.
    CHECK(BuildAutostartEntry("/o/\"q\"\\b").find("Exec=\"/o/\\\"q\\\"\\\\b\" --minimized") != std::string::npos);
    CHECK(BuildAutostartEntry("/o/$HOME`x`").find("Exec=\"/o/\\$HOME\\`x\\`\" --minimized") != std::string::npos);
}

void TestAutostartToggle() {
    fs::path cfg = MakeTempDir("autostart");
    CHECK(!IsAutostartEnabled(cfg.string()));

    CHECK(SetAutostart(true, "/usr/bin/batto", cfg.string()));
    fs::path entry = cfg / "autostart" / "batto.desktop";
    CHECK(fs::exists(entry));
    CHECK(IsAutostartEnabled(cfg.string()));
    CHECK(ReadAll(entry) == BuildAutostartEntry("/usr/bin/batto"));

    CHECK(SetAutostart(false, "/usr/bin/batto", cfg.string()));
    CHECK(!fs::exists(entry));
    CHECK(!IsAutostartEnabled(cfg.string()));
    CHECK(SetAutostart(false, "/usr/bin/batto", cfg.string()));  // removing twice is fine
}

void TestLogCrash() {
    fs::path cfg = MakeTempDir("crash");
    LogCrash("ctx", "boom", cfg.string());
    std::string text = ReadAll(cfg / "Batto" / "crash.log");
    CHECK(text.find("ctx") != std::string::npos);
    CHECK(text.find("boom") != std::string::npos);

    // An unwritable folder must not throw.
    LogCrash("ctx", "boom", "/proc/batto-cannot-create-this");
}

void TestExecutablePath() {
    CHECK(!ExecutablePath().empty());
}

}  // namespace

void RunLinuxSystemTests() {
    TestConfigHome();
    TestAutostartEntry();
    TestAutostartToggle();
    TestLogCrash();
    TestExecutablePath();
}
