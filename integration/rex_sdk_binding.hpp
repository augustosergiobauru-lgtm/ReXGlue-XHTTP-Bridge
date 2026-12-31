#pragma once
#include "xhttp_bridge.hpp"
namespace rex_xhttp::sdk {
// Explicit host-only opt-in. Not called automatically or by an XAM import.
// Caller must ensure title lifetime, bound current guest thread, and a permitted
// exact HTTPS origin; do not attach to an unsupported/unlicensed title.
// Callback dispatch is disabled even if requested by a profile.
bool attach(Profile profile) noexcept;
void detach() noexcept;
}
