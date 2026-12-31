#pragma once
#include "runtime_http.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rex_xhttp {
using Word = std::uint32_t;
enum class Error { none, unsupported, invalid_argument, invalid_handle, xhttp_incorrect_handle, invalid_memory, not_ready, transport_failure, wrong_thread, internal, insufficient_buffer };
struct Result { Word value = 0; Error error = Error::none; int transport_error = 0; };
// The embedding runtime must pin mappings for the whole call; it must never
// translate an unchecked guest pointer by casting it into a host pointer.
class GuestMemory {
public:
    virtual ~GuestMemory() = default;
    virtual bool readable(Word address, std::size_t size) const noexcept = 0;
    virtual bool writable(Word address, std::size_t size) const noexcept = 0;
    virtual bool executable(Word) const noexcept { return false; }
    virtual void read(Word address, void* out, std::size_t size) const = 0;
    virtual void write(Word address, const void* in, std::size_t size) = 0;
};
// Registers use the low 32 bits of each scalar. The embedding runtime owns all
// other guest registers and the guest's last-error translation.
using Registers = std::array<std::uint64_t, 32>;
// This profile is explicit experimental policy, NOT a claim about Xbox ABI
// flag values. An unverified or disabled profile never starts a session.
struct Profile {
    bool enabled = false;
    std::string allowed_origin; // exact HTTPS origin, no rewriting, no wildcard
    rex_http::Options tls;
    Word caller = 1;
    Word direct_access = 1;
    Word secure_request_flag = 0x00800000;
    // Other observed wrapper layouts can be explicitly selected. HTTPS
    // verification is always compulsory, regardless of guest flag placement.
    Word open_flags = 0;
    Word secure_connect_flag = 0;
    Word numeric_status_query = 0x20000013;
    // Zero disables callback registration. A nonzero mask is explicitly a
    // synthetic/externally verified completion-only profile, never inferred.
    Word completion_mask = 0;
    // Explicit opt-in for the public Xenia Edge URL-components candidate.
    // Does not authorize new connections or claim TU2 ABI verification.
    bool url_components = false;
    // Explicit experimental XHTTP registration/query compatibility; does not
    // authorize invoking a guest callback or assert a TU2 contract.
    bool status_callback_registration = false;
    // Some recompilers pass the four guest registration words without
    // inserting a leading caller. The fourth is opaque, not an auth token.
    bool unshifted_status_registration = false;
    // Independent opt-in for the observed raw SetOption and async WriteData.
    bool unshifted_set_option = false;
    bool streaming_upload = false;
    bool observe_transport = false;
    // Experimental buffered read with omitted count, only with an active
    // read-completion registration and observation consumer. Not async ABI.
    bool nullable_read_count = false;
};
struct StatusRegistration { Word callback=0, mask=0, auxiliary=0; };
// Host observations, not guest notification ABI or an authentication result.
enum class ObservationKind { upload_progress, response_headers, read_complete, transport_complete, transport_error };
struct NetworkObservation {
    ObservationKind kind;
    Word request, context, callback, mask;
    std::size_t bytes;
    rex_http::Status status;
    Word read_buffer=0; // address at copy time only; no later dereference permitted
};
struct ObservationBatch { std::vector<NetworkObservation> events; bool overflow=false; };
struct CloseRegistration { Word handle=0, callback=0, mask=0; };
struct Completion {
    Word request;
    Word session;
    Word context;
    Word callback_address; // validated guest address; never directly invoked
    rex_http::Status status;
};
// This is an internal event mailbox, NOT the original guest callback ABI.
// The embedding runtime may drain it on the owning guest thread when it has
// an authenticated, verified scheduler/callback contract.
class Bridge {
public:
    // Optional guest arena: host-owned, pinned and preinitialized with the
    // source-model BE self pointer at +4 for each 32-byte slot. Zero base
    // retains opaque lab IDs. Slots are issued once per attached lifetime.
    explicit Bridge(Profile profile, Word guest_arena_base = 0, Word guest_arena_slots = 0);
    ~Bridge();
    Bridge(const Bridge&) = delete;
    Bridge& operator=(const Bridge&) = delete;
    Result dispatch(Word ordinal, Registers& registers, GuestMemory& memory) noexcept;
    std::vector<Completion> take_completions();
    ObservationBatch take_network_observations();
    bool get_status_registration(Word handle, StatusRegistration& out) const noexcept;
    // Host-only: a pre-send closing dispatch can only refer to a live,
    // arena-backed handle with the exact registered callback and mask.
    bool pre_send_close_registration(Word handle, Word callback, Word mask) const noexcept;
    // Host-only snapshot and one-shot commit. The commit invalidates the
    // logical handle before callback execution; guest arena stays pinned.
    bool get_pre_send_close_registration(Word handle, CloseRegistration& out) const noexcept;
    Result commit_registered_close(Word caller, const CloseRegistration&) noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
