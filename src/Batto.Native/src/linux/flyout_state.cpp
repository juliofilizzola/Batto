#include "batto/linux/flyout_state.h"

namespace batto::lx {

bool WithinIconZone(int x, int anchorX, int halfWidth) {
    const int distance = x > anchorX ? x - anchorX : anchorX - x;
    return distance <= halfWidth;
}

void FlyoutState::Show(Clock::time_point /*now*/) {
    shown_ = true;
    hidePending_ = false;
}

void FlyoutState::Hide(Clock::time_point /*now*/) {
    shown_ = false;
    hidePending_ = false;
}

void FlyoutState::Toggle(Clock::time_point now) {
    if (Visible(now)) {
        Hide(now);
    } else {
        Show(now);
    }
}

void FlyoutState::Escape() {
    shown_ = false;
    hidePending_ = false;
}

void FlyoutState::HoverEnterTray(Clock::time_point /*now*/) {
    overTray_ = true;
    shown_ = true;
    hidePending_ = false;
}

void FlyoutState::HoverLeaveTray(Clock::time_point now) {
    overTray_ = false;
    ScheduleHideIfNoHover(now);
}

void FlyoutState::HoverEnterWindow(Clock::time_point /*now*/) {
    overWindow_ = true;
    hidePending_ = false;
}

void FlyoutState::HoverLeaveWindow(Clock::time_point now) {
    overWindow_ = false;
    ScheduleHideIfNoHover(now);
}

bool FlyoutState::Visible(Clock::time_point now) const {
    if (!shown_) return false;
    if (hidePending_ && now >= hideAt_) return false;
    return true;
}

void FlyoutState::ScheduleHideIfNoHover(Clock::time_point now) {
    if (overTray_ || overWindow_) return;
    hidePending_ = true;
    hideAt_ = now + kFlyoutHideDelay;
}

}  // namespace batto::lx
