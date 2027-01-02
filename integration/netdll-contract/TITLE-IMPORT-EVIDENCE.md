# Title import evidence gate (2027-01-01)

This note records public statements and configuration metadata, not a new binary
inspection or title integration.

## Confirmed by port maintainer
[Issue #2, maintainer comment](https://github.com/Spawnn-7/FIFA-16-nx/issues/2#issuecomment-8293953907)
reports these seven imports by name after inspecting two TU2 binaries:
NetDll_WSAStartup, NetDll_socket, NetDll_connect, NetDll_send, NetDll_recv,
NetDll_select, NetDll_XNetStartup. The list is explicitly non-exhaustive.
The same comment reports zero XHttp references in both binaries and no direct
network imports in CardsDLLzf. It supersedes the earlier XHttp assumption in
the build guide. These are reported imports, not independently observed calls.

## Not confirmed as title imports
All other 18 functions in the 25-export generic inventory remain unconfirmed,
including XNetDnsLookup, getsockopt, getpeername, WSARecv, WSASend,
XNetConnect and XNetGetConnectStatus. A SDK stub is not evidence of title use.

## Configuration review
The following public configuration files on main were read; no explicit
network import names, XHttp references, or title-specific network hooks
were found. The sole related match was a log-level setting.

| Public path | Git blob | Network-name/config hits |
|---|---|---:|
| app/renut_manifest.toml | a9725a801814c3fb44ac67d1a9f711425b7836d1 | 0 |
| app/renut_config.toml | ccd22a0d1d9e2dffcae23a248b8406e0da65d9fa | 0 |
| app/overrides.toml | 7f1686eab92f2087453e2a885016013487680727 | 0 |
| app/config/renut_hooks.toml | 2fff5156c6b8b045e2fc24c35ebddb0d6e3f89f8 | 0 |
| app/config/renut_funcs.toml | 08318a93f64b54b04128e04ea242b379112c04c6 | 0 |
| app/config/dll_cards.toml | 7c5ad79265393e1a492cb6bf9b9e8d210e76c079 | 0 |
| app/config/dll_powdll.toml | e17c8cd2f7554d16562e33ae344458417909fd73 | 0 |
| app/config/dll_footballcompeng.toml | 9384f490053901ed93eac1b28199ca0e54d8fda6 | 0 |
| app/katamari_switch.toml | f7ee27b08989dc0332de1b2b8e01723b910c9edc | 0 |
| app/katamari_switch_defaults.toml | e4f6491801e9fd3724543bedb79ce87ca65494e0 | 1 |

This is a limited textual metadata review, not a complete source or executable
audit. The public build guide explains locally generated code is not shipped.

## Supported diagnostic route
The port README describes backing up the normal configuration and using its
provided renut_ab.toml to collect a profile log. A user with the legitimate
installed port can optionally capture a normal startup / mode access log,
without changing network, destination, license or authentication controls.
Do not share credentials or account identifiers.
Info-level logs may not enumerate calls; an exact required import list or
supported diagnostic contract from the maintainer is still needed if the
profile contains no evidence. Neither a presence in the SDK export table nor
a successful XSocket standalone probe proves title call usage.

No title executable or proprietary module was acquired or rebuilt here.
