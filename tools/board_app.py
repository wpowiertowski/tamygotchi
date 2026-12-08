#!/usr/bin/env python3
"""Which lab app is on the board: the project name its image carries.

    tools/board_app.py PORT

Reads the partition table (at 0x8000, or at 0x10000 as Muse has it), the first
app partition's image header and its app descriptor, and prints the project
name ("muse-gadget", "sleepcast", ...), or nothing for an erased board or an
image without one. Only reads; the chip is reset into its app at the end.
Run it with ESP-IDF's Python (it has esptool): tools/lab's flash commands do.
"""
import os
import struct
import subprocess
import sys
import tempfile

TABLE_OFFSETS = (0x8000, 0x10000)
TABLE_LEN = 0xC00
APP_TYPE = 0x00
DESC_MAGIC = 0xABCD5432


def read(port, addr, size, after):
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "read.bin")
        subprocess.run(
            [sys.executable, "-m", "esptool", "--chip", "esp32s3", "-p", port,
             "--before", "default-reset", "--after", after,
             "read-flash", hex(addr), hex(size), out],
            check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
        )
        with open(out, "rb") as f:
            return f.read()


def first_app(table):
    """The offset of the factory app, else the first app partition; None without a table."""
    apps = []
    for i in range(0, len(table) - 31, 32):
        e = table[i:i + 32]
        if e[:2] != b"\xaa\x50":
            break
        ptype, subtype, offset = e[2], e[3], struct.unpack_from("<I", e, 4)[0]
        if ptype == APP_TYPE:
            apps.append((subtype != 0x00, offset))   # factory (subtype 0) sorts first
    return min(apps)[1] if apps else None


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__.strip())
    port = sys.argv[1]
    span = read(port, TABLE_OFFSETS[0], TABLE_OFFSETS[1] + TABLE_LEN - TABLE_OFFSETS[0], "no-reset")
    # A board that was never wiped can hold a stale table too (the vendor's
    # factory firmware put one at 0x8000): the one in use is the one whose app
    # is a valid image.
    name = None
    for off in TABLE_OFFSETS:
        app = first_app(span[off - TABLE_OFFSETS[0]:off - TABLE_OFFSETS[0] + TABLE_LEN])
        if app is None:
            continue
        head = read(port, app, 0x100, "no-reset")
        # Image header (24 bytes) + first segment header (8): the app
        # descriptor, whose project_name is 32 bytes at +0x30.
        if head[0] == 0xE9 and struct.unpack_from("<I", head, 0x20)[0] == DESC_MAGIC:
            name = head[0x50:0x70].split(b"\0", 1)[0].decode("ascii", "replace")
            break
    read(port, 0, 16, "watchdog-reset")   # back into the app
    if name:
        print(name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
