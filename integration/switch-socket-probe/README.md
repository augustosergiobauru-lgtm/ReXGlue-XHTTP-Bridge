# ReXGlue Socket Probe (independent, v1)

The standalone homebrew calls the **actual pinned SDK XSocket implementation**
from rexruntime. It does not boot a guest kernel, call NetDll exports, run a
title, change runtime settings, or use any game protocol. Native select and
SO_ERROR are used solely to bound/check nonblocking connect. The server is an
original 16-byte TCP diagnostic with a matching nonce; no credentials or
game data. It does not test TLS: verified TLS is covered by the separate host
lab, not by this test.

## Android / Termux
Connect phone and Switch to the same trusted Wi-Fi. Do not expose the port to
the internet. Find the phone's Wi-Fi IPv4 in Android settings. Copy server.py
to the phone's Download folder. In Termux (Python installed):
```sh
termux-setup-storage
cd ~/storage/downloads
python server.py --bind YOUR_PHONE_WIFI_IPV4
```
Replace YOUR_PHONE_WIFI_IPV4 with the phone's address (e.g. 192.168.1.23).
Keep Termux running. Port 28616/TCP must be reachable on the local network.

## Switch
Extract the SD bundle onto the SD root. Edit
switch/ReXGlue-Socket-Probe/server.txt: replace the placeholder with the same
phone IPv4, one line. Open the NRO from hbmenu, preferably in title takeover
(not Applet Mode). It prints and stores result.txt in its own folder. Wait
until RESULT; take a photo and press + to leave. If the app fails to exit,
the flushed result file may still contain evidence; report the exit failure.
Send the Switch result and Termux PASS line, which should show the same nonce.

## Acceptance
XSocket true host-mode initialization, nonblocking, connect, would-block,
send, FIONREAD + partial receives and exact response/nonce, EOF, close twice.
All stages plus actual server log must pass. No full guest export/handle
table or hardware execution can be inferred from compilation alone. No game
files are needed, no CFW changes, no external endpoints or services.
