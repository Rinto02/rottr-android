// xbox_modules.h - Xbox 360 system-module registry (xboxkrnl, xam, xbdm).
//
// The XEX import table names only xboxkrnl.exe and xam.xex. The loader registers
// each module handle; function resolution is incremental (a missing function is
// logged UNIMPL and returns a documented failure), matching the boot-loop method.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace rottr {

struct XboxModule {
    std::string name;   // e.g. "xboxkrnl.exe", "xam.xex"
    uint32_t handle;    // guest HMODULE
};

// The system modules the runtime provides. ROTTR imports only xboxkrnl.exe and
// xam.xex; xbdm.xex is registered for the debug-monitor surface.
const std::vector<std::string> &xbox_known_modules();

// A registry mapping module name -> handle, with UNIMPL logging.
class XboxModuleRegistry {
public:
    // Register all known modules; returns the next free handle base.
    void register_known(uint32_t handle_base = 0x80000000u);

    // Resolve a module by name; returns 0 if unknown.
    uint32_t find(const std::string &name) const;

    // Record an unresolved function (logged, returns a documented failure).
    void log_unimpl(const std::string &module, const std::string &fn);

    const std::vector<XboxModule> &modules() const { return mods_; }
    const std::vector<std::string> &unimpl() const { return unimpl_; }

private:
    std::vector<XboxModule> mods_;
    std::vector<std::string> unimpl_;
};

} // namespace rottr