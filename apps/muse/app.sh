#!/bin/bash
# muse, Tamygotchi's Muse app: the Muse Gadget SDK with our overlay. Run it
# through the lab:
#
#   tools/lab muse help
#
# ESP-IDF v6.0.3 comes from ~/Developer/esp/esp-idf-v6 (tools/lab setup idf)
# unless one is already active. Firmware build log: /tmp/muse_build_<board>.log.
#
# What a build does, in order:
#   1. applies apps/muse/patches/*.patch to the SDK (skipped when already applied)
#   2. installs apps/muse/avatar/muse_pixel.c as the SDK's custom avatar
#      (esp32/components/muse/avatar/, which the SDK gitignores)
#   3. builds with apps/muse/sdkconfig.tamygotchi as the last sdkconfig overlay,
#      in build-muse-<profile>-tamy/ so a stock build's sdkconfig can't mask it
set -euo pipefail
. "$(dirname "$0")/tools/env.sh"
# shellcheck source=/dev/null
. "$app/app.env"

usage() {
    cat <<'EOF'
tools/lab muse <command>

  setup                           the SDK submodule, with our patches applied
                                  on every `git submodule update` (tools/lab setup runs it)
  build   [board]                 firmware; board defaults to s3 (Waveshare 1.75C)
  flash   [board] [serial|port] [--wipe]
                                  --wipe erases the whole flash first; switching from
                                  another app needs it (docs/FLASH_MAP.md)
  monitor [board] [serial|port]   idf.py monitor on the build's ELF
  token   [board] [serial|port]   send the SDK token over serial (prompted, never stored)
  stock build|flash [board] [serial|port]
                                  the SDK as shipped: no patches' overlay, no avatar
  sim     [scenario.txt]          the SDK's UI simulator with Tamy, as the 1.75C
  shots   [out_dir]               headless PNG of every face (default build/sim-shots)
  sim-test                        the SDK's simulator tests
  preview [out_dir]               strict compiles of the avatar + GIFs (default build/avatar-gifs)
  activity-test                   host test of the activity logic (ASan/UBSan)
  save-patch apps/muse/patches/NNNN-name.patch
                                  your SDK edits as that patch, on top of the earlier ones
  log PORT OUT.log [--hours H]    the board's serial log, redacted, with Tamy's key lines

TAMY_PROBE=1 (build, flash, monitor) adds apps/muse/sdkconfig.probe: every
/chat/subscribe event logged as "tamy.probe", in build-muse-<profile>-tamy-probe/.
EOF
}

port() { "$py" "$esp32/tools/muse/ports.py" "$board" "$@"; }

# build | flash | monitor | token, and stock build | flash.
firmware() {
    need_sdk
    local wipe=0 args=() a
    for a in "$@"; do
        if [ "$a" = --wipe ]; then wipe=1; else args+=("$a"); fi
    done
    set -- ${args[@]+"${args[@]}"}
    local stock=
    if [ "$1" = stock ]; then
        stock=1
        shift
        case ${1:-} in build|flash) ;; *) die "stock takes build or flash" ;; esac
    fi
    local cmd=$1
    board=${2:-s3}
    shift $(( $# >= 2 ? 2 : $# ))

    if [ "$cmd" = token ]; then
        local p
        p=$(port "$@")
        exec "$py" "$app/tools/sdk_token.py" "$p"
    fi

    if [ "$cmd" = monitor ]; then
        local dir p
        case $board in
            s3) dir=build-muse-waveshare-s3-175c-tamy ;;
            s3-gadget) dir=build-muse-waveshare-s3-175c-gadget-tamy ;;
            *) die "monitor knows s3 and s3-gadget; for $board run idf.py monitor yourself" ;;
        esac
        [ "${TAMY_PROBE:-}" = 1 ] && dir=$dir-probe
        [ -f "$esp32/$dir/flash_args" ] || die "no build in $esp32/$dir (tools/lab muse build $board)"
        use_idf
        p=$(port "$@")
        [ -n "${IDF_EXPORT:-}" ] && . "$IDF_EXPORT" >/dev/null 2>&1
        cd "$esp32"
        exec idf.py -B "$dir" -p "$p" monitor
    fi

    use_idf
    if [ "$cmd" = flash ]; then
        local p
        p=$(port "$@")
        lab_switch_guard "$p" "$APP_PROJECT" "$wipe"
    fi

    if [ -n "$stock" ]; then
        remove_avatar
        exec "$esp32/tools/muse/board.sh" "$cmd" "$board" "$@"
    fi

    apply_patches
    install_avatar
    local extra=$app/sdkconfig.tamygotchi
    export MUSE_BUILD_SUFFIX=tamy
    if [ "${TAMY_PROBE:-}" = 1 ]; then
        extra="$extra;$app/sdkconfig.probe"
        MUSE_BUILD_SUFFIX=tamy-probe
    fi
    export MUSE_EXTRA_DEFAULTS="$extra${MUSE_EXTRA_DEFAULTS:+;$MUSE_EXTRA_DEFAULTS}"
    exec "$esp32/tools/muse/board.sh" "$cmd" "$board" "$@"
}

# The SDK's desktop UI simulator, as the Waveshare 1.75C (MUSE_SIM_BOARD=w175:
# 466 x 466 round panel with side keys). Needs CMake >= 3.24, Ninja and a C
# compiler; SDL2 and LVGL are fetched by CMake on first configure.
simdir=$here/build/simulator
sim_build() {
    need_sdk
    install_avatar
    [ -f "$simdir/build.ninja" ] ||
        cmake -S "$esp32/simulator" -B "$simdir" -G Ninja -DCMAKE_BUILD_TYPE=Debug
    cmake --build "$simdir" --parallel
}

shots() {
    local out=${1:-$here/build/sim-shots} face
    export MUSE_SIM_BOARD=${MUSE_SIM_BOARD:-w175}
    sim_build
    mkdir -p "$out"
    for face in boot idle listening thinking speaking error off happy; do
        printf 'face=%s\nwifi=connected\nble=connected\npaired=true\nlink=online\nbattery=72\nusb=false\nadvance=900\n' \
            "$face" > "$out/.scenario.txt"
        SDL_VIDEODRIVER=dummy "$simdir/muse_simulator" --headless --scenario "$out/.scenario.txt" \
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
}

# Tamy's animations as GIFs, without a board or ESP-IDF, through the SDK's own
# make_gifs.py, so the frames are exactly what the firmware draws.
preview() {
    need_sdk
    local out=${1:-$here/build/avatar-gifs} xgcc
    "$py" -c 'import PIL' 2>/dev/null || die "needs Pillow (tools/lab setup)"
    # The SDK's checks for a custom avatar: no warnings with -Wall -Wextra.
    cc -O2 -Wall -Wextra -Werror -c -I "$esp32/components/muse" \
        "$app/avatar/muse_pixel.c" -o /dev/null
    # The firmware's own compiler, when ESP-IDF is installed: its GCC warns where
    # the host's clang doesn't (maybe-uninitialized), and the firmware build
    # treats warnings as errors. Flags as the IDF build passes them.
    xgcc=$(ls "$IDF_TOOLS_PATH"/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin/xtensa-esp32s3-elf-gcc 2>/dev/null | tail -1 || true)
    if [ -n "$xgcc" ]; then
        "$xgcc" -O2 -std=gnu23 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare \
            -c -I "$esp32/components/muse" "$app/avatar/muse_pixel.c" -o /dev/null
        echo "firmware compiler: ok"
    fi
    "$py" "$esp32/tools/muse/make_gifs.py" --src "$app/avatar/muse_pixel.c" "$out"
}

# tamy_activity.c (patches/0003) on the host, under the sanitizers.
activity_test() {
    need_sdk
    apply_patches
    local muse=$esp32/components/muse exe=$here/build/activity_test
    mkdir -p "$here/build"
    cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
        -I "$muse" "$app/tests/activity_test.c" "$muse/tamy_activity.c" -o "$exe"
    "$exe"
}

# git submodule update runs tools/submodule-update.sh in this clone: the pinned
# commit, then our patches in the working tree (never committed upstream).
# Writing the hook again also moves clones set up before the lab reorg, whose
# hook named tools/submodule-update.sh, to its new place.
setup() {
    echo "== muse: SDK submodule, with apps/muse/patches applied locally"
    git -C "$here" config submodule.third_party/muse-gadget-sdk.update "!$app/tools/submodule-update.sh"
    git -C "$here" submodule update --init
    need_sdk
    apply_patches   # also when the pin was already checked out (git skips the update then)
}

# Tamy's lines for the key log: the probe, activity, connection changes,
# boots and errors.
MUSE_LOG_KEY='tamy\.(activity|probe)|muse_chat_session: (disconnect|connected)|link\.heartbeat|link\.main: boot|E \(|Guru|panic|abort'

cmd=${1:-help}
[ $# -gt 0 ] && shift
case $cmd in
    help|-h|--help) usage ;;
    setup) setup ;;
    build|flash|monitor|token|stock) firmware "$cmd" "$@" ;;
    sim) sim_build; MUSE_SIM_BOARD=${MUSE_SIM_BOARD:-w175} exec "$simdir/muse_simulator" ${1:+--scenario "$1"} ;;
    shots) shots "$@" ;;
    sim-test)
        sim_build
        # Upstream's tests pick their own panels; some assume the default.
        env -u MUSE_SIM_BOARD ctest --test-dir "$simdir" --output-on-failure
        ;;
    preview) preview "$@" ;;
    activity-test) activity_test ;;
    save-patch) exec "$app/tools/save-patch.sh" "$@" ;;
    log)
        [ $# -ge 2 ] || die "usage: tools/lab muse log PORT OUT.log [--hours H]"
        exec "$py" "$here/tools/serial_log.py" --key "$MUSE_LOG_KEY" "$@"
        ;;
    *) usage >&2; die "unknown command: $cmd" ;;
esac
