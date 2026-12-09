#include "batto/linux/gtk_bridge.h"

#include <gtk/gtk.h>
#include <systemd/sd-event.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>

#include "batto/linux/loop.h"

namespace batto::lx {
namespace {

// One frame at 60 Hz. GTK's frame clock and input events are served at this rate while the card is visible.
constexpr uint64_t kFrameMicros = 16000;

}  // namespace

GtkBridge::GtkBridge(EventLoop& loop) : loop_(loop) {}

GtkBridge::~GtkBridge() {
    sd_event_source_unref(timer_);
}

bool GtkBridge::Init() {
    // The card is a small static list: the CPU renderer keeps GPU and Vulkan layers out of the process.
    // A user who sets GSK_RENDERER explicitly keeps their choice (overwrite = 0).
    setenv("GSK_RENDERER", "cairo", 0);
    return gtk_init_check() == TRUE;
}

int GtkBridge::OnTimer(sd_event_source* source, uint64_t /*usec*/, void* userdata) {
    auto* self = static_cast<GtkBridge*>(userdata);
    self->Pump();
    if (self->active_) {
        // Time sources fire once: arm the next frame, then re-enable it.
        sd_event_source_set_time_relative(source, kFrameMicros);
        sd_event_source_set_enabled(source, SD_EVENT_ON);
    }
    return 0;
}

void GtkBridge::Pump() {
    // Non-blocking: prepare, poll with no wait, check and dispatch whatever GLib has ready.
    g_main_context_iteration(g_main_context_default(), FALSE);
}

void GtkBridge::SetPumping(bool active) {
    if (active == active_) return;
    active_ = active;

    if (!active) {
        // Pump once more so GTK processes the hide that was just requested; then stop the frames.
        Pump();
        if (timer_) sd_event_source_set_enabled(timer_, SD_EVENT_OFF);
        return;
    }
    if (!timer_) {
        if (sd_event_add_time_relative(loop_.Raw(), &timer_, CLOCK_MONOTONIC, kFrameMicros, 0, OnTimer, this) < 0) {
            throw std::runtime_error("sd_event_add_time_relative failed for GTK frames");
        }
    } else {
        sd_event_source_set_time_relative(timer_, kFrameMicros);
    }
    sd_event_source_set_enabled(timer_, SD_EVENT_ON);
    Pump();  // show the window now rather than at the next frame
}

}  // namespace batto::lx
