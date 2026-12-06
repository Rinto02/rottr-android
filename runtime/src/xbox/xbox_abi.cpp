#include "xbox/xbox_abi.h"

// xbox_abi.cpp - out-of-line anchor + a couple of non-inline helpers.
//
// Keeping a translation unit here lets the host test link a real static
// library and lets the Android build add more ABI glue (stack args, varargs)
// without touching the header.

namespace rottr {

// The 360 ABI passes the first 8 integer args in r3..r10. This returns how
// many register slots are available before spilling to the stack.
int ppc_register_arg_slots() { return 8; }

} // namespace rottr