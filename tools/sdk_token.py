#!/usr/bin/env python3
"""Send a Muse Gadgets SDK token to a gadget over its serial console.

    tools/sdk_token.py PORT

The token comes from $MUSE_SDK_TOKEN, else a hidden prompt; never from the
command line, so it stays out of shell history. Same handshake as the SDK's
web flasher (web-flasher/sdk-token.js): send "\\n>sdk_token=<token>\\n" at
115200 baud every 3 s until the gadget answers "@sdk_token ok" (it stores the
token in NVS and restarts) or "@sdk_token error ...", for at most 25 s.
Needs pyserial (tools/setup.sh puts it in .venv).
"""
import getpass
import os
import re
import sys
import time

TOKEN_RE = re.compile(r"^mgst_[A-Za-z0-9_-]{42}[AEIMQUYcgkosw048]$")
ANSWER_RE = re.compile(rb"@sdk_token (ok|error \S+)")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__.strip())
    port = sys.argv[1]
    token = os.environ.get("MUSE_SDK_TOKEN") or getpass.getpass("SDK token (mgst_...): ")
    token = token.strip()
    if not TOKEN_RE.match(token):
        sys.exit("that doesn't look like an SDK token (gadgets.muse.ai/settings/sdk-tokens)")

    import serial

    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.2
    s.dtr = s.rts = False   # no reset: talk to the running firmware
    s.open()
    time.sleep(1)           # a gadget restarted by the port opening boots first
    deadline = time.monotonic() + 25
    buf = b""
    next_send = 0.0
    while time.monotonic() < deadline:
        if time.monotonic() >= next_send:
            s.write(f"\n>sdk_token={token}\n".encode())
            next_send = time.monotonic() + 3
        buf = (buf + s.read(4096))[-8192:]
        m = ANSWER_RE.search(buf)
        if m:
            answer = m.group(1).decode()
            print(f"@sdk_token {answer}")
            sys.exit(0 if answer == "ok" else 1)
    sys.exit(f"no answer from {port} in 25 s: is the firmware running, and the port right?")


if __name__ == "__main__":
    main()
