# XHTTP notification evidence and integration gate (v0.7)

## Independent public evidence

XeniOS publishes a BSD-licensed XHTTP implementation and an independent hardware
corpus, attributed by its authors to a Jasper Xbox 360, kernel/XAM 2.0.17559,
2026-10-31. This project did not run that capture itself.

Sources (repository xenios-jp/XeniOS):
- [implementation](https://github.com/xenios-jp/XeniOS/blob/HEAD/src/xenia/kernel/xam/xam_xhttp.cc), blob 2629b00d3e48b3ecf73c03150a4ca623e36f9791
- [hardware results](https://github.com/xenios-jp/XeniOS/blob/HEAD/src/xenia/kernel/xam/testing/xam__gen_xhttp.json), blob 3b87363e3400bc2e6d427ec747dd6b6ab77fb51d
- [test corpus](https://github.com/xenios-jp/XeniOS/blob/HEAD/tools/xamgen/corpus/xhttp.py), blob c3a95e1065bd5a482720b7b57b3aec7536814f37
- [recorder documentation](https://github.com/xenios-jp/XeniOS/blob/HEAD/tools/xamgen/README.md), blob 3732cfdf20d085a65a5905dfd88d8ac4111de105

The two scenarios "status callback" and "close order" each capture three
closing callbacks before any send. The recorder captures five PPC argument
slots; variable handles and pointer addresses are deliberately not compared.
For all six notifications, argument 2 is 0, argument 3 is 0x800, and argument
5 is 4. The other argument meanings and payload layout are independently
modeled by the source implementation, not established by those captures.

| PPC slot | Meaning in source | Hardware evidence |
| --- | --- | --- |
| r3 | handle | dynamic value omitted |
| r4 | context | zero in all six pre-send closure callbacks |
| r5 | status | 0x800 in all six |
| r6 | guest information pointer | dynamic value omitted |
| r7 | information length | 4 in all six |

Registration: XHttpSetStatusCallback(caller, handle, callback, mask, reserved)
returns previous callback; first registration returns zero with last-error
zero, second returns the original pointer with last-error zero. Invalid
handle returns zero with last-error 0x2EF2 (12018). Masks 0xFFFFFFFF and 0x800
were tested. Children inherit the registration on creation; QueryOption(1)
returns a 4-byte callback pointer. Closing a connection before the request
does not implicitly close that request (both explicit closes succeed).

Status values:
- 0x800 HANDLE_CLOSING: hardware observed, pre-send zero context only.
- 0x4000 REDIRECT, 0x20000 HEADERS_AVAILABLE, 0x80000 READ_COMPLETE,
  0x100000 WRITE_COMPLETE, 0x200000 REQUEST_ERROR, 0x400000 SENDREQUEST_COMPLETE:
  source model only, no hardware network completion capture in this corpus.
  The source models request error as two big-endian words (API and error).
  No assertion of FIFA compatibility or live response semantics.

Other differences to investigate separately: async flag 0x10000000; access
type 0; connect with port 0 and secure flag on connection; source query status
level 0xFFFE and numeric modifier 0x20000000. Do not silently replace current
profile or apply these findings to the title without validating its ABI.

## This change

The new host-only notification packer accepts only the observed zero-context
closing case and an externally verified callback contract (five arguments).
For a live guest handle it checks the source-model layout (BE handle word at
handle+4, four bytes, readable range, aligned handle) rather than creating a
fake handle. The SDK adapter passes the five words through the existing verified
callback gate and actual FunctionDispatcher::ExecuteTrap. It does not acquire
a guest heap lease across guest execution. The caller must pin the live handle,
registration and callback through return. The handle+4 assumption is a
deliberately restrictive source-model precondition, not a hardware finding.

The current bridge has synthetic integer handles and cascading close semantics;
these are incompatible with the source model and the measured independent close
order. That must change before wiring this helper to the actual CloseHandle
export. SetStatusCallback remains a stub; the helper is not automatically
called, no callback address is assumed, and no FIFA TU2 callback is verified.
There is no network completion dispatch or authentication response generation.
Original TLS verification, authentication and license handling are unchanged.

Host test:
```
g++ -std=c++17 -Wall -Wextra -Werror -pthread -Iinclude -Iintegration integration/test_xhttp_notification.cpp -o /tmp/test-xhttp-notification
/tmp/test-xhttp-notification
```
Four assertion groups: five-word ABI, mask/contract validation, BE payload and
bounds, fail-closed network/error notifications. This tests only the packer,
not execution of original guest code on Switch.
