#pragma once
#include <chrono>

#include "batto/device.h"

namespace batto::lx {

// The card stays open this long after the pointer leaves both the tray and the card.
inline constexpr auto kFlyoutHideDelay = std::chrono::milliseconds(300);

// Half-width, in pixels, of the zone around the tray icon's click position that counts as hovering the icon.
// About half a tray icon: a wider zone opens the card over the neighbouring icons.
inline constexpr int kTrayIconHalfWidth = 12;

// True when x is within `halfWidth` pixels of the anchor's x (the icon centre learned from a click).
bool WithinIconZone(int x, int anchorX, int halfWidth);

// Open/closed state of the flyout, driven by clicks and by pointer enter/leave events.
// Pure logic: the caller passes the current time, so the delay is testable without a timer. Loop thread only.
class FlyoutState {
public:
    void Show(Clock::time_point now);
    void Hide(Clock::time_point now);
    void Toggle(Clock::time_point now);
    void Escape();

    void HoverEnterTray(Clock::time_point now);
    void HoverLeaveTray(Clock::time_point now);
    void HoverEnterWindow(Clock::time_point now);
    void HoverLeaveWindow(Clock::time_point now);

    // Open now, after any pending hide delay has passed.
    bool Visible(Clock::time_point now) const;

private:
    void ScheduleHideIfNoHover(Clock::time_point now);

    bool shown_ = false;
    bool overTray_ = false;
    bool overWindow_ = false;
    bool hidePending_ = false;
    Clock::time_point hideAt_{};
};

}  // namespace batto::lx
