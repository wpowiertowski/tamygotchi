#!/bin/bash
# The SDK's desktop UI simulator with Tamy, as the Waveshare 1.75C
# (MUSE_SIM_BOARD=w175: 466 x 466 round panel with side keys).
#
#   tools/sim.sh build               # configure + build in build/simulator
#   tools/sim.sh run [scenario.txt]  # interactive window (F1..F7 states, H happy,
#                                    # Space push-to-talk, P screenshot, Esc quit)
#   tools/sim.sh shots [out_dir]     # headless PNG of every face (default build/sim-shots)
#   tools/sim.sh test                # the SDK's simulator tests (ctest)
#
# Needs CMake >= 3.24, Ninja and a C compiler; SDL2 and LVGL are fetched by
# CMake on first configure. MUSE_SIM_BOARD overrides the panel.
set -euo pipefail
. "$(dirname "$0")/env.sh"
need_sdk
cmd=${1:-run}
[ $# -gt 0 ] && shift
bdir=$here/build/simulator
sim=$bdir/muse_simulator
export MUSE_SIM_BOARD=${MUSE_SIM_BOARD:-w175}

build() {
    install_avatar
    [ -f "$bdir/build.ninja" ] ||
        cmake -S "$esp32/simulator" -B "$bdir" -G Ninja -DCMAKE_BUILD_TYPE=Debug
    cmake --build "$bdir" --parallel
}

case $cmd in
    build) build ;;
    run)
        build
        exec "$sim" ${1:+--scenario "$1"}
        ;;
    shots)
        build
        out=${1:-$here/build/sim-shots}
        mkdir -p "$out"
        for face in boot idle listening thinking speaking error off happy; do
            printf 'face=%s\nwifi=connected\nble=connected\npaired=true\nlink=online\nbattery=72\nusb=false\nadvance=900\n' \
                "$face" > "$out/.scenario.txt"
            SDL_VIDEODRIVER=dummy "$sim" --headless --scenario "$out/.scenario.txt" \
                --screenshot "$out/$face.ppm" >/dev/null
        done
        rm -f "$out/.scenario.txt"
        if "$py" -c 'import PIL' 2>/dev/null; then
            "$py" - "$out" <<'PY'
import glob, os, sys
from PIL import Image
for p in glob.glob(os.path.join(sys.argv[1], "*.ppm")):
    Image.open(p).save(p[:-4] + ".png")
    os.remove(p)
PY
        fi
        echo "$MUSE_SIM_BOARD screenshots in $out"
        ;;
    test)
        build
        # Upstream's tests pick their own panels; some assume the default.
        env -u MUSE_SIM_BOARD ctest --test-dir "$bdir" --output-on-failure
        ;;
    *) die "unknown command $cmd (build|run|shots|test)" ;;
esac
