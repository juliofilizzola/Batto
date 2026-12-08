#pragma once
#include <windows.h>

#include <vector>

#include "batto/device.h"

namespace batto::win {

// Ring of one segment per device, drawn with GDI+. Port of IconGenerator.RenderSummaryBitmap (C#).
// `hdc` is the target device context; `x`, `y`, `size` are in device pixels.
void DrawSummaryRing(HDC hdc, int x, int y, int size, const std::vector<const DeviceInfo*>& devices);

// Tray icon: the summary ring rendered at the system small-icon size. Caller frees it with DestroyIcon.
HICON CreateTrayIcon(const std::vector<const DeviceInfo*>& devices);

// Small-icon size that the shell expects (16, 20, 24 or 32).
int TrayIconSize();

}  // namespace batto::win
