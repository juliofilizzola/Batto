#include "batto/linux/notifier.h"
#include "check.h"

using namespace batto;
using namespace batto::lx;

namespace {

void TestNotifyArgs() {
    NotificationPayload warning;
    warning.title = "Bateria baixa";
    warning.message = "Fone XM5 está com 20%";
    warning.isWarning = true;

    NotifyArgs args = NotifyArgsFor(warning);
    CHECK(args.appName == "Batto");
    CHECK(args.icon == "battery-caution");
    CHECK(args.summary == "Bateria baixa");
    CHECK(args.body == "Fone XM5 está com 20%");

    NotificationPayload info = warning;
    info.isWarning = false;
    CHECK(NotifyArgsFor(info).icon == "bluetooth");
}

}  // namespace

void RunNotifierTests() {
    TestNotifyArgs();
}
