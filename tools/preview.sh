#!/bin/bash
# Render every animation of Tamy's avatar to GIFs, without a board or ESP-IDF.
#
#   tools/preview.sh [out_dir]     # default: build/avatar-gifs
#
# Uses the SDK's own preview tool (esp32/tools/muse/make_gifs.py), so the
# frames are exactly what the firmware draws. Needs a C compiler and Pillow
# (tools/setup.sh puts it in .venv).
set -euo pipefail
. "$(dirname "$0")/env.sh"
need_sdk
out=${1:-$here/build/avatar-gifs}

"$py" -c 'import PIL' 2>/dev/null || die "needs Pillow (tools/setup.sh)"

# The SDK's checks for a custom avatar: no warnings with -Wall -Wextra.
cc -O2 -Wall -Wextra -Werror -c -I "$esp32/components/muse" \
    "$here/tamy/avatar/muse_pixel.c" -o /dev/null

# The firmware's own compiler, when ESP-IDF is installed: its GCC warns where
# the host's clang doesn't (maybe-uninitialized), and the firmware build
# treats warnings as errors. Flags as the IDF build passes them.
xgcc=$(ls "$IDF_TOOLS_PATH"/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc 2>/dev/null | tail -1 || true)
if [ -n "$xgcc" ]; then
    "$xgcc" -O2 -std=gnu23 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare \
        -c -I "$esp32/components/muse" "$here/tamy/avatar/muse_pixel.c" -o /dev/null
    echo "firmware compiler: ok"
fi

"$py" "$esp32/tools/muse/make_gifs.py" --src "$here/tamy/avatar/muse_pixel.c" "$out"
