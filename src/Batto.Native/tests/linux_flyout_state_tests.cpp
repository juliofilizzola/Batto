#include <chrono>
#include <string>
#include <vector>

#include "batto/linux/flyout_service.h"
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

// Needs a session bus only to build the service; nothing is exported. Skipped where there is none (CI).
void TestTrayPointerHover() {
    EventLoop loop;
    auto bus = Bus::OpenUser(loop);
    if (!bus) return;
    bool visible = false;
    FlyoutService service(loop, *bus, [&visible](bool v, int, int) { visible = v; });
    service.SetAnchor(1000, 1060);

    service.TrayPointer(1030, 1060, 1920, 1080);  // the next icon
    CHECK(!visible);
    service.TrayPointer(970, 1060, 1920, 1080);  // the previous icon
    CHECK(!visible);
    service.TrayPointer(1000, 1060, 1920, 1080);
    CHECK(visible);

    // The pointer leaves the panel straight from the icon, then comes back to it: the card opens again.
    service.SetTrayHover(false);
    loop.ScheduleOnce(kFlyoutHideDelay + std::chrono::milliseconds(100), [&loop] { loop.Quit(0); });
    loop.Run();
    CHECK(!visible);
    service.TrayPointer(1000, 1060, 1920, 1080);
    CHECK(visible);
}

// A click is remembered per screen layout: switching monitors restores the click made on that layout.
void TestAnchorFollowsScreenLayout() {
    EventLoop loop;
    auto bus = Bus::OpenUser(loop);
    if (!bus) return;
    bool visible = false;
    std::vector<std::string> asked;
    FlyoutService service(loop, *bus, [&visible](bool v, int, int) { visible = v; });
    service.SetOnLayout([&](const std::string& layout) {
        asked.push_back(layout);
        if (layout == "1242x698") service.SetAnchor(950, 670);  // saved earlier for the laptop screen
    });

    service.TrayPointer(950, 670, 1242, 698);
    CHECK(asked.size() == 1 && asked[0] == "1242x698");
    CHECK(service.Layout() == "1242x698");
    CHECK(visible);

    // A bigger monitor: the laptop's icon position does not apply there, and nothing is saved for it yet.
    service.TrayPointer(950, 1060, 1920, 1080);
    CHECK(asked.size() == 2 && asked[1] == "1920x1080");
    loop.ScheduleOnce(kFlyoutHideDelay + std::chrono::milliseconds(100), [&loop] { loop.Quit(0); });
    loop.Run();
    CHECK(!visible);
    service.TrayPointer(950, 1060, 1920, 1080);
    CHECK(!visible);
}

// A click before the KWin script reports anything is kept for the first layout it reports.
void TestClickBeforeFirstLayoutIsKept() {
    EventLoop loop;
    auto bus = Bus::OpenUser(loop);
    if (!bus) return;
    bool visible = false;
    int asked = 0;
    FlyoutService service(loop, *bus, [&visible](bool v, int, int) { visible = v; });
    service.SetOnLayout([&asked](const std::string&) { ++asked; });
    service.SetAnchor(950, 670);
    service.TrayPointer(950, 670, 1242, 698);
    CHECK(asked == 0);
    CHECK(visible);
}

}  // namespace

void RunFlyoutStateTests() {
    TestIconZone();
    TestTrayPointerHover();
    TestAnchorFollowsScreenLayout();
    TestClickBeforeFirstLayoutIsKept();
    TestEnterTrayOpens();
    TestLeavingTrayClosesAfterDelay();
    TestEnteringCardCancelsHide();
    TestCardKeepsOpenAfterTrayLeaves();
    TestLeavingCardClosesWhenTrayNotHovered();
    TestToggleAlternates();
    TestEscapeCloses();
}
