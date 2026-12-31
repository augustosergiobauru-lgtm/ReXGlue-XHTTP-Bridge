#pragma once
#include "xhttp_bridge.hpp"
#include "sdk_callback_gate.hpp"
#include "xhttp_notification.hpp"
#include "close_dispatch.hpp"
namespace rex_xhttp::sdk {
// Explicit host-only opt-in. Not called automatically or by an XAM import.
// Caller must ensure title lifetime, bound current guest thread, and a permitted
// exact HTTPS origin; do not attach to an unsupported/unlicensed title.
// Optional status_callback_registration enables registration and QueryOption(1),
// not automatic callback dispatch. Explicit title-owner detach is mandatory.
bool attach(Profile profile) noexcept;
void detach() noexcept;
// Drain real host transport observations on the attached owner thread. No guest execution.
bool take_network_observations(ObservationBatch& out) noexcept;
// Host-only bridge to ReXGlue's real trap dispatcher. Not called by XHTTP
// or enabled for TU2. Caller must supply externally verified metadata and
// keep the title, registered function and guest stack alive during execution.
CallbackResult dispatch_verified_callback(const CallbackContract&, const CallbackInvocation&) noexcept;
// Host-only one-shot closing transaction, NOT called from the original
// CloseHandle export. A title maintainer must verify the TU2 contract first.
// Invalidates the logical handle before entering the guest callback; the
// pinned arena survives until detach. No network/authentication notification.
CloseDispatchResult close_verified_xhttp_pre_send(Word caller,Word handle,
                                                   const CallbackContract&) noexcept;
}
