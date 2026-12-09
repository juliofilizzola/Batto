#pragma once
#include <cstdint>

// Opaque systemd handle.
struct sd_event_source;

namespace batto::lx {

class EventLoop;

// Runs GLib/GTK on the sd-event loop, so the card window and D-Bus share one thread.
// GLib is pumped from a timer only while the card is visible; with the card hidden the daemon wakes for
// nothing from GTK. Loop thread only.
class GtkBridge {
public:
    explicit GtkBridge(EventLoop& loop);
    ~GtkBridge();
    GtkBridge(const GtkBridge&) = delete;
    GtkBridge& operator=(const GtkBridge&) = delete;

    // gtk_init_check. False when there is no display.
    bool Init();

    // Pump GLib every frame interval while `active` (the card is visible), and stop when it is not.
    void SetPumping(bool active);

private:
    void Pump();
    static int OnTimer(sd_event_source* source, uint64_t usec, void* userdata);

    EventLoop& loop_;
    sd_event_source* timer_ = nullptr;
    bool active_ = false;
};

}  // namespace batto::lx
