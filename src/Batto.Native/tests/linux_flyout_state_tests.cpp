#include <chrono>

#include "batto/linux/flyout_state.h"
#include "check.h"

using namespace batto;
using namespace batto::lx;

namespace {

Clock::time_point At(int ms) {
    return Clock::time_point{} + std::chrono::milliseconds(ms);
}

void TestEnterTrayOpens() {
    FlyoutState s;
    s.HoverEnterTray(At(0));
    CHECK(s.Visible(At(0)));
}

void TestLeavingTrayClosesAfterDelay() {
    FlyoutState s;
    s.HoverEnterTray(At(0));
    s.HoverLeaveTray(At(100));
    CHECK(s.Visible(At(399)));   // still inside the delay
    CHECK(!s.Visible(At(400)));  // 300 ms after the leave
}

void TestEnteringCardCancelsHide() {
    FlyoutState s;
    s.HoverEnterTray(At(0));
    s.HoverLeaveTray(At(100));
    s.HoverEnterWindow(At(200));
    CHECK(s.Visible(At(1000)));
}

void TestCardKeepsOpenAfterTrayLeaves() {
    FlyoutState s;
    s.HoverEnterTray(At(0));
    s.HoverEnterWindow(At(10));
    s.HoverLeaveTray(At(20));
    CHECK(s.Visible(At(1000)));
}

void TestLeavingCardClosesWhenTrayNotHovered() {
    FlyoutState s;
    s.HoverEnterTray(At(0));
    s.HoverEnterWindow(At(10));
    s.HoverLeaveTray(At(20));
    s.HoverLeaveWindow(At(500));
    CHECK(s.Visible(At(799)));
    CHECK(!s.Visible(At(800)));
}

void TestToggleAlternates() {
    FlyoutState s;
    s.Toggle(At(0));
    CHECK(s.Visible(At(0)));
    s.Toggle(At(10));
    CHECK(!s.Visible(At(10)));
}

void TestEscapeCloses() {
    FlyoutState s;
    s.Show(At(0));
    s.Escape();
    CHECK(!s.Visible(At(0)));
}

void TestIconZone() {
    CHECK(WithinIconZone(1000, 1000, 24));
    CHECK(WithinIconZone(1024, 1000, 24));
    CHECK(WithinIconZone(976, 1000, 24));
    CHECK(!WithinIconZone(1025, 1000, 24));
    CHECK(!WithinIconZone(900, 1000, 24));
}

}  // namespace

void RunFlyoutStateTests() {
    TestIconZone();
    TestEnterTrayOpens();
    TestLeavingTrayClosesAfterDelay();
    TestEnteringCardCancelsHide();
    TestCardKeepsOpenAfterTrayLeaves();
    TestLeavingCardClosesWhenTrayNotHovered();
    TestToggleAlternates();
    TestEscapeCloses();
}
