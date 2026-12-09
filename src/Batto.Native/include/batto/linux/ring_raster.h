#pragma once
#include <cstdint>
#include <vector>

#include "batto/device.h"

namespace batto::lx {

// Tray icon pixels in ARGB32, four bytes per pixel in the order A, R, G, B, row by row (the SNI IconPixmap format).
struct IconPixmap {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> argb;
};

// Ring geometry for a square icon: centre, radius of the stroke centreline, stroke width.
struct RingGeometry {
    float cx = 0;
    float cy = 0;
    float radius = 0;
    float stroke = 0;
};

RingGeometry GeometryFor(int size);

// Port of IconGenerator (C#) / ring.cpp (Windows): one segment per device, filled by battery level.
IconPixmap RenderRing(const std::vector<const DeviceInfo*>& devices, int size);

}  // namespace batto::lx
