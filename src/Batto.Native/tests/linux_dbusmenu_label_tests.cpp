#include <string>

#include "batto/linux/tray_service.h"
#include "check.h"

using namespace batto::lx;

namespace {

void TestEscapeMenuLabel() {
    CHECK(EscapeMenuLabel("Fone_XM5") == "Fone__XM5");
    CHECK(EscapeMenuLabel("Mouse") == "Mouse");
    CHECK(EscapeMenuLabel("") == "");
    CHECK(EscapeMenuLabel("__") == "____");
}

}  // namespace

void RunDbusmenuLabelTests() {
    TestEscapeMenuLabel();
}
