#pragma once
#include "xhttp_bridge.hpp"
#include "sdk_callback_gate.hpp"
#include "xhttp_notification.hpp"
namespace rex_xhttp::sdk {
// Explicit host-only opt-in. Not called automatically or by an XAM import.
// Caller must ensure title lifetime, bound current guest thread, and a permitted
// exact HTTPS origin; do not attach to an unsupported/unlicensed title.
// Optional status_callback_registration enables registration and QueryOption(1),
// not automatic callback dispatch. Explicit title-owner detach is mandatory.
bool attach(Profile profile) noexcept;
void detach() noexcept;
// Host-only bridge to ReXGlue's real trap dispatcher. Not called by XHTTP
// or enabled for TU2. Caller must supply externally verified metadata and
// keep the title, registered function and guest stack alive during execution.
CallbackResult dispatch_verified_callback(const CallbackContract&, const CallbackInvocation&) noexcept;
// Host-only pre-send handle close path using the observed console notification
// shape and independent XeniOS pointer model. The caller must own a live guest
// handle block, verified TU2 contract and the callback's entire lifetime.
CallbackResult dispatch_observed_xhttp_close(const CallbackContract&, Word notify_mask,
                                            const XhttpNotification&) noexcept;
}
