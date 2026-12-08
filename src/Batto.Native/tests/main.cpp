#include "check.h"

int g_failures = 0;

void RunCoreTests();
void RunMonitorTests();

int main() {
    RunCoreTests();
    RunMonitorTests();
    if (g_failures == 0) std::printf("OK: all tests passed\n");
    return g_failures == 0 ? 0 : 1;
}
