#pragma once
#include <string>

namespace batto::win {

// HKCU\...\Run entry that starts Batto with Windows (same value name as earlier versions).
bool IsAutostartEnabled();
void SetAutostart(bool enabled, const std::wstring& exePath);

// Windows 11 hides new tray icons in the overflow menu. Sets IsPromoted=1 on entries of this exe. Returns count.
int PromoteOwnTrayIcons(const std::wstring& exePath);

// True when Windows apps use the light theme (AppsUseLightTheme=1).
bool WindowsUsesLightTheme();

// Appends one entry to %APPDATA%\Batto\crash.log. Never throws.
void LogCrash(const std::string& context, const std::string& detail);

std::wstring ExecutablePath();

}  // namespace batto::win
