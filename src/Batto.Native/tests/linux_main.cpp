#include "check.h"

int g_failures = 0;

void RunLinuxSystemTests();
void RunBluezModelTests();
void RunLoopTests();
void RunLogitechTests();
void RunRingRasterTests();
void RunTrayModelTests();
void RunDbusmenuLabelTests();
void RunNotifierTests();
void RunFlyoutStateTests();
void RunFlyoutModelTests();

int main() {
    RunLinuxSystemTests();
    RunBluezModelTests();
    RunLoopTests();
    RunLogitechTests();
    RunRingRasterTests();
    RunTrayModelTests();
    RunDbusmenuLabelTests();
    RunNotifierTests();
    RunFlyoutStateTests();
    RunFlyoutModelTests();
    if (g_failures == 0) std::printf("OK: linux tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
