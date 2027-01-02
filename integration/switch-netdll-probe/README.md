# ReXGlue NetDll Probe — standalone Switch guest ABI lab
This follows the successful independent Linux guest-export runtime test.
It runs the public runtime in tool mode, no title image, and calls the actual
guest NetDll wrappers with PPC registers, SDK-managed guest buffers, XHostThread
last-error state and object-table handles. Only the private IPv4 of the
original lab server is used. The default guest network gate is verified closed;
it is enabled inside this standalone process only for the independent test
and restored. Neither XNetStartup nor WSAStartup proves authentication.

## User test
Copy the switch folder to the SD root. Keep the previous XSocket probe installed:
the new NRO will reuse /switch/ReXGlue-Socket-Probe/server.txt (or use a new
server.txt in its own folder if present). Start the same original server.py
from the previous test, with the same phone IPv4 and port 28616. Both devices
must be on the same private Wi-Fi. Start ReXGlue-NetDll-Probe through hbmenu
in full-memory title takeover, not Applet Mode. Runtime setup requires more
memory than the previous XSocket-only probe.

Send a photograph of the Switch result and the corresponding Termux PASS line.
The nonce shown in both must match. /switch/ReXGlue-NetDll-Probe/result.txt
is flushed after each test. NETWORK PASS is separate from RESULT PASS: the
latter also requires normal runtime shutdown. If it freezes, send result.txt
and note where it stopped. No game files required and no game modifications.
