#include "batto/win/ring.h"

#include <gdiplus.h>

#include <algorithm>

#include "batto/battery.h"

#pragma comment(lib, "gdiplus.lib")

namespace batto::win {
namespace {

using namespace Gdiplus;

constexpr float kSegmentGapDegrees = 12.0f;

// Scoped GDI+ session: started only while drawing, so the memory is released between redraws.
class GdiplusSession {
public:
    GdiplusSession() {
        GdiplusStartupInput input;
        ok_ = GdiplusStartup(&token_, &input, nullptr) == Ok;
    }
    ~GdiplusSession() {
        if (ok_) GdiplusShutdown(token_);
    }
    bool ok() const { return ok_; }

private:
    ULONG_PTR token_ = 0;
    bool ok_ = false;
};

Color ToColor(std::string_view hex, BYTE alpha = 255) {
    // "#RRGGBB"
    auto nibble = [](char c) -> BYTE {
        if (c >= '0' && c <= '9') return static_cast<BYTE>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<BYTE>(c - 'a' + 10);
        if (c >= 'A' && c <= 'F') return static_cast<BYTE>(c - 'A' + 10);
        return 0;
    };
    auto byteAt = [&](size_t i) { return static_cast<BYTE>((nibble(hex[i]) << 4) | nibble(hex[i + 1])); };
    return Color(alpha, byteAt(1), byteAt(3), byteAt(5));
}

Color FaixaColor(BatteryFaixa faixa) {
    return ToColor(GetHexColor(faixa));
}

void DrawDeviceRing(Graphics& g, const RectF& box, float stroke, const std::vector<const DeviceInfo*>& devices) {
    if (devices.empty()) {
        // Idle: faint full ring so the icon stays visible with no devices
        Pen idle(Color(70, 255, 255, 255), stroke);
        g.DrawEllipse(&idle, box);
        return;
    }

    const int count = static_cast<int>(devices.size());
    const float gap = count > 1 ? kSegmentGapDegrees : 0.0f;
    const float segment = (360.0f - gap * count) / count;

    Pen track(Color(70, 255, 255, 255), stroke);
    for (int i = 0; i < count; ++i) {
        const DeviceInfo& d = *devices[i];
        // Start at 12 o'clock, offset by half a gap so the first segment is centred
        float start = -90.0f + gap / 2.0f + i * (segment + gap);
        g.DrawArc(&track, box, start, segment);

        if (!d.isConnected || !d.batteryLevel) continue;
        int level = std::clamp(*d.batteryLevel, 0, 100);
        if (level <= 0) continue;

        Pen fill(FaixaColor(GetFaixa(level)), stroke);
        g.DrawArc(&fill, box, start, segment * level / 100.0f);
    }
}

}  // namespace

int TrayIconSize() {
    int size = GetSystemMetrics(SM_CXSMICON);
    if (size <= 0) size = 16;
    if (size <= 18) return 16;
    if (size <= 22) return 20;
    if (size <= 28) return 24;
    return 32;
}

void DrawSummaryRing(HDC hdc, int x, int y, int size, const std::vector<const DeviceInfo*>& devices) {
    GdiplusSession session;
    if (!session.ok()) return;

    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);

    float stroke = size >= 24 ? 4.5f : (size >= 20 ? 3.8f : 3.2f);
    float inset = stroke / 2.0f + 0.5f;
    RectF box(x + inset, y + inset, size - 2 * inset, size - 2 * inset);
    DrawDeviceRing(g, box, stroke, devices);
}

HICON CreateTrayIcon(const std::vector<const DeviceInfo*>& devices) {
    GdiplusSession session;
    if (!session.ok()) return nullptr;

    const int size = TrayIconSize();
    Bitmap bitmap(size, size, PixelFormat32bppARGB);
    {
        Graphics g(&bitmap);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.Clear(Color(0, 0, 0, 0));

        float stroke = size >= 24 ? 4.5f : (size >= 20 ? 3.8f : 3.2f);
        float inset = stroke / 2.0f + 0.5f;
        RectF box(inset, inset, size - 2 * inset, size - 2 * inset);
        DrawDeviceRing(g, box, stroke, devices);
    }

    HICON icon = nullptr;
    bitmap.GetHICON(&icon);
    return icon;
}

}  // namespace batto::win
