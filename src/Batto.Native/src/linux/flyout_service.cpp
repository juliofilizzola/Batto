#include "batto/linux/flyout_service.h"

#include <systemd/sd-bus.h>
#include <systemd/sd-bus-vtable.h>

#include <cerrno>
#include <cstdint>

namespace batto::lx {
namespace {

constexpr const char* kInvalidArgs = "org.freedesktop.DBus.Error.InvalidArgs";

const sd_bus_vtable kFlyoutVtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Show", "ii", "", FlyoutService::OnShow, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Hide", "", "", FlyoutService::OnHide, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Toggle", "", "", FlyoutService::OnToggle, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Escape", "", "", FlyoutService::OnEscape, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("HoverTray", "b", "", FlyoutService::OnHoverTray, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("HoverWindow", "b", "", FlyoutService::OnHoverWindow, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("TrayPointer", "iiii", "", FlyoutService::OnTrayPointer, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END
};

int ReplyEmpty(sd_bus_message* m) {
    return sd_bus_reply_method_return(m, "");
}

// Reads the service object back from userdata, as every method needs it.
FlyoutService* Self(void* userdata) {
    return static_cast<FlyoutService*>(userdata);
}

}  // namespace

FlyoutService::FlyoutService(EventLoop& loop, Bus& session, VisibilityFn onVisibility)
    : loop_(loop), session_(session), onVisibility_(std::move(onVisibility)) {}

FlyoutService::~FlyoutService() {
    *alive_ = false;
    sd_bus_slot_unref(slot_);
}

bool FlyoutService::Start() {
    return sd_bus_add_object_vtable(session_.Raw(), &slot_, kPath, kInterface, kFlyoutVtable, this) >= 0;
}

void FlyoutService::Publish() {
    const bool visible = state_.Visible(Clock::now());
    if (visible == lastVisible_) return;
    lastVisible_ = visible;
    // While the pointer is on the icon, the card is centred on the pointer: it is exactly over the icon.
    const int iconX = trayHover_ ? pointerX_ : anchorX_;
    if (onVisibility_) onVisibility_(visible, iconX, anchorY_);
}

// A hide is decided by a deadline, not by an event: check again once the delay has passed.
void FlyoutService::PublishAfterHideDelay() {
    std::weak_ptr<bool> alive = alive_;
    loop_.ScheduleOnce(kFlyoutHideDelay, [this, alive] {
        if (alive.lock()) Publish();
    });
}

int FlyoutService::OnShow(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    FlyoutService* self = Self(userdata);
    int32_t x = 0;
    int32_t y = 0;
    if (sd_bus_message_read(m, "ii", &x, &y) < 0) return -EINVAL;
    self->SetAnchor(x, y);
    self->state_.Show(Clock::now());
    self->Publish();
    return ReplyEmpty(m);
}

int FlyoutService::OnHide(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    FlyoutService* self = Self(userdata);
    self->state_.Hide(Clock::now());
    self->Publish();
    return ReplyEmpty(m);
}

void FlyoutService::Toggle() {
    state_.Toggle(Clock::now());
    Publish();
}

void FlyoutService::Escape() {
    state_.Escape();
    Publish();
}

void FlyoutService::SetTrayHover(bool inside) {
    trayHover_ = inside;  // also reset when the pointer leaves the panel, or the next hover would be ignored
    ApplyHover(inside, &FlyoutState::HoverEnterTray, &FlyoutState::HoverLeaveTray);
}

void FlyoutService::SetAnchor(int x, int y) {
    hasAnchor_ = true;
    anchorX_ = x;
    anchorY_ = y;
}

void FlyoutService::TrayPointer(int x, int y, int screensWidth, int screensHeight) {
    (void)y;  // the panel itself is checked by the KWin script; the zone is horizontal
    pointerX_ = x;
    const std::string layout = std::to_string(screensWidth) + "x" + std::to_string(screensHeight);
    if (layout != layout_) {
        // A click made before the first report belongs to this layout: keep it. Otherwise the icon has moved.
        const bool keepClick = layout_.empty() && hasAnchor_;
        layout_ = layout;
        if (!keepClick) {
            hasAnchor_ = false;
            if (trayHover_) SetTrayHover(false);
            if (onLayout_) onLayout_(layout_);
        }
    }
    if (!hasAnchor_) return;  // not calibrated yet: a click on the icon sets the anchor
    const bool inside = WithinIconZone(x, anchorX_, kTrayIconHalfWidth);
    if (inside == trayHover_) return;
    SetTrayHover(inside);
}

void FlyoutService::SetWindowHover(bool inside) {
    ApplyHover(inside, &FlyoutState::HoverEnterWindow, &FlyoutState::HoverLeaveWindow);
}

void FlyoutService::ApplyHover(bool inside, void (FlyoutState::*enter)(Clock::time_point),
                               void (FlyoutState::*leave)(Clock::time_point)) {
    if (inside) {
        (state_.*enter)(Clock::now());
    } else {
        (state_.*leave)(Clock::now());
        PublishAfterHideDelay();
    }
    Publish();
}

int FlyoutService::OnToggle(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    Self(userdata)->Toggle();
    return ReplyEmpty(m);
}

int FlyoutService::OnEscape(sd_bus_message* m, void* userdata, sd_bus_error* /*error*/) {
    Self(userdata)->Escape();
    return ReplyEmpty(m);
}

int FlyoutService::OnHoverTray(sd_bus_message* m, void* userdata, sd_bus_error* error) {
    int inside = 0;
    if (sd_bus_message_read(m, "b", &inside) < 0) return sd_bus_error_set_const(error, kInvalidArgs, "expected a bool");
    Self(userdata)->SetTrayHover(inside != 0);
    return ReplyEmpty(m);
}

int FlyoutService::OnTrayPointer(sd_bus_message* m, void* userdata, sd_bus_error* error) {
    int32_t x = 0;
    int32_t y = 0;
    int32_t screensWidth = 0;
    int32_t screensHeight = 0;
    if (sd_bus_message_read(m, "iiii", &x, &y, &screensWidth, &screensHeight) < 0) {
        return sd_bus_error_set_const(error, kInvalidArgs, "expected four ints");
    }
    Self(userdata)->TrayPointer(x, y, screensWidth, screensHeight);
    return ReplyEmpty(m);
}

int FlyoutService::OnHoverWindow(sd_bus_message* m, void* userdata, sd_bus_error* error) {
    int inside = 0;
    if (sd_bus_message_read(m, "b", &inside) < 0) return sd_bus_error_set_const(error, kInvalidArgs, "expected a bool");
    Self(userdata)->SetWindowHover(inside != 0);
    return ReplyEmpty(m);
}

}  // namespace batto::lx
