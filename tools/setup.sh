#!/bin/bash
# One-time development setup for Tamygotchi on macOS (Linux: install the same
# packages with your package manager).
#
#   tools/setup.sh           # submodule, host tools, .venv
#   tools/setup.sh idf       # also ESP-IDF v6.0.3 for the ESP32-S3
#
# Everything stays under ~/Developer: ESP-IDF in ~/Developer/esp/esp-idf-v6,
# its tools in ~/Developer/esp/espressif (IDF_TOOLS_PATH), not ~/esp or
# ~/.espressif as upstream's README suggests. tools/build.sh finds them there.
set -euo pipefail
. "$(dirname "$0")/env.sh"

echo "== SDK submodule"
git -C "$here" submodule update --init

if command -v brew >/dev/null 2>&1; then
    echo "== Homebrew: cmake ninja dfu-util python3"
    brew install cmake ninja dfu-util python3
fi

echo "== .venv (Pillow for GIFs, pyserial for the token and ports)"
[ -x "$here/.venv/bin/python3" ] || python3 -m venv "$here/.venv"
"$here/.venv/bin/python3" -m pip install --quiet --upgrade pip pillow pyserial

if [ "${1:-}" = idf ]; then
    echo "== ESP-IDF v6.0.3 in $TAMY_IDF (tools in $IDF_TOOLS_PATH)"
    if [ ! -d "$TAMY_IDF" ]; then
        mkdir -p "$(dirname "$TAMY_IDF")"
        git clone -b v6.0.3 --recursive --shallow-submodules --depth 1 \
            https://github.com/espressif/esp-idf.git "$TAMY_IDF"
    fi
    "$TAMY_IDF/install.sh" esp32s3
fi

echo
echo "Ready. Next:"
echo "  tools/preview.sh            # Tamy's animations as GIFs"
echo "  tools/sim.sh run            # the UI simulator as the 1.75C"
[ -f "$TAMY_IDF/export.sh" ] && echo "  tools/build.sh build        # firmware" ||
    echo "  tools/setup.sh idf          # ESP-IDF, for firmware builds"
