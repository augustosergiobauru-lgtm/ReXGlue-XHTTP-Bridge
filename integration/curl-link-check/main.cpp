// Build-only target: not a Switch launcher, never executed or distributed.
#include "runtime_http.hpp"
int main() {
    rex_http::Runtime runtime;
    auto s = runtime.open_session();
    auto c = runtime.connect(s, "https://example.invalid");
    auto r = runtime.open_request(c, "GET", "/");
    runtime.send(r);
    runtime.poll(0);
    runtime.cancel(r);
    runtime.close(r);
    runtime.close(c);
    runtime.close(s);
    return 0;
}
