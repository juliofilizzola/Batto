#include "batto/linux/ring_raster.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

#include "batto/battery.h"

namespace batto::lx {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegreesPerTurn = 360.0;
constexpr double kSegmentGapDegrees = 12.0;
constexpr double kPercentScale = 100.0;
constexpr int kSupersample = 4;
constexpr uint8_t kOpaque = 255;
constexpr uint8_t kTrackAlpha = 70;  // the empty part of a segment is a faint white track
constexpr uint8_t kTrackChannel = 255;
constexpr int kLargeIconSize = 24;
constexpr int kMediumIconSize = 20;
constexpr float kStrokeLarge = 4.5f;
constexpr float kStrokeMedium = 3.8f;
constexpr float kStrokeSmall = 3.2f;
constexpr float kEdgeInset = 0.5f;
constexpr int kHexDigitsPerChannel = 2;
constexpr int kHexBase = 16;

struct Rgb {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

uint8_t HexByte(std::string_view text, size_t at) {
    int value = 0;
    for (size_t i = 0; i < kHexDigitsPerChannel; ++i) {
        const char c = text[at + i];
        int digit = 0;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        value = value * kHexBase + digit;
    }
    return static_cast<uint8_t>(value);
}

// "#RRGGBB" from GetHexColor.
Rgb ParseHexColor(std::string_view hex) {
    return Rgb{HexByte(hex, 1), HexByte(hex, 3), HexByte(hex, 5)};
}

// One device's part of the ring, in degrees clockwise from 12 o'clock.
struct Part {
    double start = 0;
    double span = 0;
    double fillSpan = 0;  // 0 when the segment has no fill
    Rgb fill;
};

struct Layout {
    bool idle = false;  // no devices: the whole ring is track
    std::vector<Part> parts;
};

Layout BuildLayout(const std::vector<const DeviceInfo*>& devices) {
    Layout layout;
    if (devices.empty()) {
        layout.idle = true;
        return layout;
    }

    const double count = static_cast<double>(devices.size());
    const double gap = devices.size() > 1 ? kSegmentGapDegrees : 0.0;
    const double segment = (kDegreesPerTurn - gap * count) / count;

    for (size_t i = 0; i < devices.size(); ++i) {
        Part part;
        part.start = gap / 2.0 + static_cast<double>(i) * (segment + gap);
        part.span = segment;

        const DeviceInfo& d = *devices[i];
        if (d.isConnected && d.batteryLevel) {
            const int level = std::clamp(*d.batteryLevel, 0, 100);
            if (level > 0) {
                part.fillSpan = segment * level / kPercentScale;
                part.fill = ParseHexColor(GetHexColor(GetFaixa(level)));
            }
        }
        layout.parts.push_back(part);
    }
    return layout;
}

struct Sample {
    bool hit = false;
    Rgb rgb;
    uint8_t alpha = 0;
};

// What lies under the point (x, y) in pixel space.
Sample Evaluate(const Layout& layout, const RingGeometry& g, double x, double y) {
    const double dx = x - g.cx;
    const double dy = y - g.cy;
    if (std::abs(std::hypot(dx, dy) - g.radius) > g.stroke / 2.0) return {};

    if (layout.idle) return Sample{true, Rgb{kTrackChannel, kTrackChannel, kTrackChannel}, kTrackAlpha};

    // Clockwise from 12 o'clock: y grows downwards, so 12 o'clock is dy < 0.
    double degrees = std::atan2(dx, -dy) * 180.0 / kPi;
    if (degrees < 0) degrees += kDegreesPerTurn;

    for (const Part& part : layout.parts) {
        if (degrees < part.start || degrees >= part.start + part.span) continue;
        if (part.fillSpan > 0 && degrees < part.start + part.fillSpan) {
            return Sample{true, part.fill, kOpaque};
        }
        return Sample{true, Rgb{kTrackChannel, kTrackChannel, kTrackChannel}, kTrackAlpha};
    }
    return {};
}

}  // namespace

RingGeometry GeometryFor(int size) {
    const float stroke = size >= kLargeIconSize ? kStrokeLarge : (size >= kMediumIconSize ? kStrokeMedium : kStrokeSmall);
    const float inset = stroke / 2.0f + kEdgeInset;
    RingGeometry g;
    g.cx = static_cast<float>(size) / 2.0f;
    g.cy = static_cast<float>(size) / 2.0f;
    g.radius = (static_cast<float>(size) - 2.0f * inset) / 2.0f;
    g.stroke = stroke;
    return g;
}

IconPixmap RenderRing(const std::vector<const DeviceInfo*>& devices, int size) {
    IconPixmap img;
    if (size <= 0) return img;
    img.width = size;
    img.height = size;
    img.argb.assign(static_cast<size_t>(size) * size * 4, 0);

    const Layout layout = BuildLayout(devices);
    const RingGeometry g = GeometryFor(size);
    const double step = 1.0 / kSupersample;
    const double samples = kSupersample * kSupersample;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            // Supersampling: average the samples inside the pixel. Colours are weighted by alpha.
            double alphaSum = 0;
            double red = 0, green = 0, blue = 0;
            for (int sj = 0; sj < kSupersample; ++sj) {
                for (int si = 0; si < kSupersample; ++si) {
                    const Sample s = Evaluate(layout, g, x + (si + 0.5) * step, y + (sj + 0.5) * step);
                    if (!s.hit) continue;
                    const double a = s.alpha / 255.0;
                    alphaSum += a;
                    red += s.rgb.r * a;
                    green += s.rgb.g * a;
                    blue += s.rgb.b * a;
                }
            }
            if (alphaSum <= 0) continue;

            const size_t i = (static_cast<size_t>(y) * size + x) * 4;
            img.argb[i] = static_cast<uint8_t>(std::lround(alphaSum / samples * 255.0));
            img.argb[i + 1] = static_cast<uint8_t>(std::lround(red / alphaSum));
            img.argb[i + 2] = static_cast<uint8_t>(std::lround(green / alphaSum));
            img.argb[i + 3] = static_cast<uint8_t>(std::lround(blue / alphaSum));
        }
    }
    return img;
}

}  // namespace batto::lx
