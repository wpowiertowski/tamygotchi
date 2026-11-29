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

echo "== SDK submodule, with tamy/patches applied locally"
# git submodule update runs tools/submodule-update.sh in this clone: the pinned
# commit, then our patches in the working tree (never committed upstream).
git -C "$here" config submodule.third_party/muse-gadget-sdk.update "!$here/tools/submodule-update.sh"
git -C "$here" submodule update --init
apply_patches   # also when the pin was already checked out (git skips the update then)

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
