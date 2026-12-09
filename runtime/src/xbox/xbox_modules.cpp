#include "xbox/xbox_modules.h"

namespace rottr {

const std::vector<std::string> &xbox_known_modules() {
    // The XEX import table has exactly these two system modules. xbdm is the
    // debug monitor and is provided for completeness; it is not imported by
    // this title. Everything else in the static-library list is linked into
    // the guest image, not imported at runtime.
    static const std::vector<std::string> kMods = {
        "xboxkrnl.exe", "xam.xex", "xbdm.xex",
    };
    return kMods;
}

void XboxModuleRegistry::register_known(uint32_t handle_base) {
    mods_.clear();
    uint32_t h = handle_base;
    for (const std::string &n : xbox_known_modules()) {
        mods_.push_back({n, h});
        h += 0x10000;
    }
}

uint32_t XboxModuleRegistry::find(const std::string &name) const {
    for (const XboxModule &m : mods_)
        if (m.name == name)
            return m.handle;
    return 0;
}

void XboxModuleRegistry::log_unimpl(const std::string &module,
                                   const std::string &fn) {
    unimpl_.push_back("UNIMPL " + module + "!" + fn);
}

} // namespace rottr