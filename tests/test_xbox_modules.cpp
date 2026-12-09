#include "xbox/xbox_modules.h"
#include "test_common.h"

using namespace rottr;

static void run() {
    CHECK(xbox_known_modules().size() == 3);

    XboxModuleRegistry reg;
    reg.register_known(0x80000000u);
    CHECK(reg.modules().size() == 3);
    CHECK(reg.find("xboxkrnl.exe") == 0x80000000u);
    CHECK(reg.find("xam.xex") != 0);
    CHECK(reg.find("NOPE") == 0);

    reg.log_unimpl("XAM", "XamCreateEnumerationHandle");
    CHECK(reg.unimpl().size() == 1);
    CHECK(reg.unimpl()[0] == "UNIMPL XAM!XamCreateEnumerationHandle");
}
TEST_MAIN("xbox_modules")