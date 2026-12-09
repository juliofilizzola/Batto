#pragma once
#include <string>
#include <string_view>

namespace batto::lx {

// Config folder root: $XDG_CONFIG_HOME, or ~/.config when it is unset or empty.
std::string ResolveConfigHome(std::string_view xdgConfigHome, std::string_view home);

// Desktop entry that starts Batto with the session (XDG autostart). Same content as the C# LinuxAutostart.
std::string BuildAutostartEntry(const std::string& exePath);

// <configHome>/autostart/batto.desktop exists.
bool IsAutostartEnabled(const std::string& configHome);

// Writes or removes <configHome>/autostart/batto.desktop. Returns false on I/O failure.
bool SetAutostart(bool enabled, const std::string& exePath, const std::string& configHome);

// Absolute path of the running executable (/proc/self/exe), or empty when unknown.
std::string ExecutablePath();

// Appends one line to <configHome>/Batto/crash.log. Never throws.
void LogCrash(const std::string& context, const std::string& detail, const std::string& configHome);

}  // namespace batto::lx
