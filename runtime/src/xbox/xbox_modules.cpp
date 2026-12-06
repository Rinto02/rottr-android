#include "xbox/xbox_modules.h"

namespace rottr {

const std::vector<std::string> &xbox_known_modules() {
    static const std::vector<std::string> kMods = {
        "XBOXKRNL", "xam.xex", "D3D9LTCG", "XAPILIB", "XNET", "XONLINE",
        "XAUTH", "XSOCPST", "XPARTY", "XGRAPHC", "XAUDIO2", "XAPO",
        "XMCORE", "XMP", "XMIC", "XHV2", "LIBCPMT", "DXHTTP", "LINK",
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