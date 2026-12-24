#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "batto/linux/flyout_state.h"
#include "batto/linux/loop.h"

// Opaque sd-bus handles.
struct sd_bus_slot;
struct sd_bus_message;
struct sd_bus_error;

namespace batto::lx {

// org.batto.Flyout on the session bus: the KWin hover script and the tray click call these methods.
// Show/Hide changes are reported through the visibility callback, with the cursor position of the last Show.
// Runs on the loop thread.
class FlyoutService {
public:
    // visible: whether the card should be shown now. x: icon centre; y: the click height, to pick the monitor.
    using VisibilityFn = std::function<void(bool visible, int x, int y)>;
    // layout: screen size as "WIDTHxHEIGHT". Called when it changes, so the owner can restore that layout's anchor.
    using LayoutFn = std::function<void(const std::string& layout)>;

    FlyoutService(EventLoop& loop, Bus& session, VisibilityFn onVisibility);
    ~FlyoutService();
    FlyoutService(const FlyoutService&) = delete;
    FlyoutService& operator=(const FlyoutService&) = delete;

    static constexpr const char* kPath = "/org/batto/Flyout";
    static constexpr const char* kInterface = "org.batto.Flyout";

    // Exports the object. False when it cannot be added to the bus.
    bool Start();

    // Same actions as the D-Bus methods, for the tray click and for the card window.
    void Toggle();
    void Escape();
    void SetTrayHover(bool inside);
    void SetWindowHover(bool inside);

    // The tray click position of the Batto icon (learned from Activate). Until it is known, the tray hover is off.
    void SetAnchor(int x, int y);
    // Pointer position while it is over the panel, and the size of all screens together. A new size drops the
    // anchor (the icon moved with the layout) and asks for the one saved for that size. Hovering is decided here.
    void TrayPointer(int x, int y, int screensWidth, int screensHeight);
    void SetOnLayout(LayoutFn fn) { onLayout_ = std::move(fn); }
    // Current screen layout as "WIDTHxHEIGHT"; empty until the KWin script reports the pointer.
    const std::string& Layout() const { return layout_; }

    // sd-bus entry points, referenced by the vtable. Not for direct use.
    static int OnShow(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnHide(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnToggle(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnEscape(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnHoverTray(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnHoverWindow(sd_bus_message* m, void* userdata, sd_bus_error* error);
    static int OnTrayPointer(sd_bus_message* m, void* userdata, sd_bus_error* error);

private:
    void Publish();
    void PublishAfterHideDelay();
    void ApplyHover(bool inside, void (FlyoutState::*enter)(Clock::time_point), void (FlyoutState::*leave)(Clock::time_point));

    EventLoop& loop_;
    Bus& session_;
    VisibilityFn onVisibility_;
    FlyoutState state_;
    bool lastVisible_ = false;
    bool hasAnchor_ = false;
    int anchorX_ = 0;
    int anchorY_ = 0;
    bool trayHover_ = false;  // last value sent to the state machine from the pointer
    int pointerX_ = 0;       // last pointer x over the panel, used to centre the card while hovering
    std::string layout_;
    LayoutFn onLayout_;
    sd_bus_slot* slot_ = nullptr;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);  // guards callbacks that outlive this object
};

}  // namespace batto::lx
