#!/usr/bin/env python3
"""Record a board's serial log to a file, redacted, across resets.

    tools/serial_log.py PORT OUT.log [--hours H] [--key REGEX]

Opens PORT at 115200 with DTR/RTS low, appends every line to OUT.log, and
keeps going across board resets and USB re-plugs until H hours (default 1)
have passed. (On the 1.75C, opening the port resets the board anyway: its USB
Serial/JTAG treats an open as a reset.) Each line is redacted on the way in:
SDK tokens (mgst_...) and Wi-Fi network names never reach the file. Lines
matching --key (default: boots and errors) also go to OUT.key.log, with the
time, for a quick read; an app passes its own (tools/lab muse log adds the
Tamygotchi probe, activity and connection lines). Needs pyserial (.venv).
"""
import argparse
import re
import sys
import time

import serial

TOKEN = re.compile(r"mgst_[A-Za-z0-9_-]+")
SSID = re.compile(r"(saved network|first:|ssid[=:]?|SSID[=:]?)\s*\"?[^\s,\")]+")
DEFAULT_KEY = r"boot:|E \(|Guru|panic|abort"


def clean(line: str) -> str:
    line = TOKEN.sub("mgst_<redacted>", line)
    return SSID.sub(r"\1 <ssid>", line)


def open_port(port):
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.5
    s.dtr = s.rts = False   # no reset
    s.open()
    return s


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("port")
    ap.add_argument("out")
    ap.add_argument("--hours", type=float, default=1.0)
    ap.add_argument("--key", default=DEFAULT_KEY, help="regex for OUT.key.log (default: boots and errors)")
    a = ap.parse_args()
    key = re.compile(a.key)
    key_path = re.sub(r"\.log$", "", a.out) + ".key.log"
    end = time.time() + a.hours * 3600
    s = None
    buf = b""
    with open(a.out, "a", buffering=1) as f, open(key_path, "a", buffering=1) as k:
        stamp = time.strftime("%Y-%m-%d %H:%M:%S %Z")
        for out in (f, k):
            out.write(f"--- serial_log: {a.port} from {stamp} for {a.hours:g} h ---\n")
        while time.time() < end:
            if s is None:
                try:
                    s = open_port(a.port)
                except (serial.SerialException, OSError):
                    time.sleep(2)   # unplugged or resetting: try again
                    continue
            try:
                buf += s.read(4096)
            except (serial.SerialException, OSError):
                s.close()
                s = None
                continue
            *lines, buf = buf.split(b"\n")
            for raw in lines:
                t = clean(raw.decode("utf-8", "replace").replace("\r", "")).rstrip()
                f.write(t + "\n")
                if key.search(t):
                    k.write(time.strftime("%H:%M:%S ") + t + "\n")
        for out in (f, k):
            out.write(f"--- serial_log: ended {time.strftime('%Y-%m-%d %H:%M:%S %Z')} ---\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
