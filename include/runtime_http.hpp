#pragma once
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace rex_http {
using Handle = std::uint64_t;
enum class State { created, active, completed, failed, cancelled };
struct Options {
    long connect_timeout_ms = 3000;
    long timeout_ms = 10000;
    std::size_t max_response_bytes = 1024 * 1024;
    // Empty selects the TLS backend's standard trust policy.
    // For a controlled test service only, an operator may select an explicit CA.
    std::string ca_file;
};
struct Status {
    State state = State::created;
    long http_status = 0;
    int transport_error = 0;
    std::size_t received_bytes = 0;
    double elapsed_seconds = 0;
    std::size_t uploaded_bytes = 0;
    std::size_t received_header_bytes = 0;
};
struct Event { Handle request; Status status; };
struct UrlParts { std::string host, port, path, query; };

// Host-side C++ interface. No guest ABI, platform identity, or game-specific
// protocol is assumed. All methods must run on the constructing thread.
class Runtime {
public:
    Runtime();
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    Handle open_session(Options options = {});
    Handle connect(Handle session, const std::string& https_origin);
    Handle open_request(Handle connection, const std::string& method, const std::string& path);
    void add_header(Handle request, const std::string& name, const std::string& value);
    void write(Handle request, const void* data, std::size_t count);
    void set_timeouts(Handle request, long connect_ms, long total_ms);
    void set_receive_idle_timeout(Handle request, long ms);
    void set_no_reuse(Handle request);
    // Known total length, with more bytes supplied by write while active.
    void send_stream(Handle request, std::size_t total);
    void send(Handle request);
    void poll(int wait_ms = 0);
    Status status(Handle request) const;
    std::string headers(Handle request) const;
    std::string read(Handle request, std::size_t max_bytes);
    std::vector<Event> take_events();
    void cancel(Handle request);
    void close(Handle handle);

    static UrlParts parse_https_url(const std::string& url);
    static std::string build_https_url(const UrlParts& parts);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
