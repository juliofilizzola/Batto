#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "batto/linux/ring_raster.h"
#include "check.h"

using namespace batto;
using namespace batto::lx;

namespace {

struct Argb {
    int a, r, g, b;
};

Argb PixelAt(const IconPixmap& img, int x, int y) {
    const size_t i = (static_cast<size_t>(y) * img.width + x) * 4;
    return {img.argb[i], img.argb[i + 1], img.argb[i + 2], img.argb[i + 3]};
}

// Pixel that sits on the ring at `degrees` clockwise from 12 o'clock.
void PixelOnRing(int size, double degrees, int& x, int& y) {
    const RingGeometry g = GeometryFor(size);
    const double rad = degrees * M_PI / 180.0;
    x = static_cast<int>(std::floor(g.cx + g.radius * std::sin(rad)));
    y = static_cast<int>(std::floor(g.cy - g.radius * std::cos(rad)));
}

DeviceInfo Device(const std::string& id, bool connected, int level) {
    DeviceInfo d;
    d.id = id;
    d.isConnected = connected;
    if (level >= 0) {
        d.batteryLevel = level;
        d.hasBatteryInfo = true;
    }
    return d;
}

void TestGeometry() {
    RingGeometry g32 = GeometryFor(32);
    CHECK(g32.stroke == 4.5f);
    CHECK(g32.cx == 16.0f);
    CHECK(g32.radius == 13.25f);
    CHECK(GeometryFor(16).stroke == 3.2f);
    CHECK(GeometryFor(20).stroke == 3.8f);
}

void TestFullHighBatterySegment() {
    DeviceInfo d = Device("dev-1", true, 100);
    IconPixmap img = RenderRing({&d}, 32);
    int x = 0, y = 0;
    PixelOnRing(32, 90, x, y);  // 3 o'clock
    Argb p = PixelAt(img, x, y);
    CHECK(p.a == 255);
    CHECK(p.r == 0x22 && p.g == 0xC5 && p.b == 0x5E);  // #22C55E, High band

    CHECK(PixelAt(img, 0, 0).a == 0);     // corner is outside the ring
    CHECK(PixelAt(img, 16, 16).a == 0);   // centre is empty
}

void TestHalfBatteryFillsOnlyItsShare() {
    DeviceInfo d = Device("dev-1", true, 50);
    IconPixmap img = RenderRing({&d}, 32);
    int x = 0, y = 0;

    PixelOnRing(32, 90, x, y);  // inside the 0 to 180 degree fill
    Argb filled = PixelAt(img, x, y);
    CHECK(filled.a == 255);
    CHECK(filled.r == 0x38 && filled.g == 0xBD && filled.b == 0xF8);  // #38BDF8, Medium band

    PixelOnRing(32, 270, x, y);  // beyond the fill: track only
    Argb track = PixelAt(img, x, y);
    CHECK(track.a >= 60 && track.a <= 80);
    CHECK(track.r == 255 && track.g == 255 && track.b == 255);
}

void TestTwoDevicesLeaveAGapAtTwelve() {
    DeviceInfo a = Device("dev-a", true, 100);
    DeviceInfo b = Device("dev-b", true, 100);
    IconPixmap img = RenderRing({&a, &b}, 32);
    int x = 0, y = 0;
    PixelOnRing(32, 0, x, y);  // 12 o'clock sits in the gap
    CHECK(PixelAt(img, x, y).a == 0);
}

void TestDisconnectedShowsTrackOnly() {
    DeviceInfo d = Device("dev-1", false, 100);
    IconPixmap img = RenderRing({&d}, 32);
    int x = 0, y = 0;
    PixelOnRing(32, 90, x, y);
    Argb p = PixelAt(img, x, y);
    CHECK(p.a >= 60 && p.a <= 80);
    CHECK(p.r == 255 && p.g == 255 && p.b == 255);
}

void TestIdleRingWithNoDevices() {
    IconPixmap img = RenderRing({}, 32);
    int x = 0, y = 0;
    PixelOnRing(32, 90, x, y);
    CHECK(PixelAt(img, x, y).a >= 60 && PixelAt(img, x, y).a <= 80);
    PixelOnRing(32, 270, x, y);
    CHECK(PixelAt(img, x, y).a >= 60 && PixelAt(img, x, y).a <= 80);
}

void TestPixmapSize() {
    DeviceInfo d = Device("dev-1", true, 100);
    IconPixmap img = RenderRing({&d}, 32);
    CHECK(img.width == 32);
    CHECK(img.height == 32);
    CHECK(img.argb.size() == 32u * 32u * 4u);
}

}  // namespace

void RunRingRasterTests() {
    TestGeometry();
    TestFullHighBatterySegment();
    TestHalfBatteryFillsOnlyItsShare();
    TestTwoDevicesLeaveAGapAtTwelve();
    TestDisconnectedShowsTrackOnly();
    TestIdleRingWithNoDevices();
    TestPixmapSize();
}
