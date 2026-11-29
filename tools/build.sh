#!/bin/bash
# Build, flash and talk to Tamygotchi: the Muse Gadget SDK with our overlay.
#
#   tools/build.sh build   [board]            # board defaults to s3 (Waveshare 1.75C)
#   tools/build.sh flash   [board] [serial|port]
#   tools/build.sh monitor [board] [serial|port]   # idf.py monitor on the build's ELF
#   tools/build.sh token   [board] [serial|port]   # send the SDK token over serial
#   tools/build.sh stock build|flash [board] [serial|port]   # the SDK as shipped
#
# TAMY_PROBE=1 (build, flash, monitor) adds tamy/sdkconfig.probe: every
# /chat/subscribe event logged as "tamy.probe", in build-muse-<profile>-tamy-probe/.
#
# ESP-IDF v6.0.3 comes from ~/Developer/esp/esp-idf-v6 (tools/setup.sh idf)
# unless one is already active. Build log: /tmp/muse_build_<board>.log.
#
# What the overlay does, in order:
#   1. applies tamy/patches/*.patch to the SDK (skipped when already applied)
#   2. installs tamy/avatar/muse_pixel.c as the SDK's custom avatar
#      (esp32/components/muse/avatar/, which the SDK gitignores)
#   3. builds with tamy/sdkconfig.tamygotchi as the last sdkconfig overlay,
#      in build-muse-<profile>-tamy/ so a stock build's sdkconfig can't mask it
set -euo pipefail
. "$(dirname "$0")/env.sh"
need_sdk

# A token on the command line lands in shell history: refuse it (never echo it).
for a in "$@"; do
    case $a in
        mgst_*) die "don't pass the SDK token as an argument (it's now in your shell history: remove it there).
Run 'tools/build.sh token' and paste it at the prompt, or: pbpaste | tools/build.sh token" ;;
    esac
done

stock=
if [ "${1:-}" = stock ]; then
    stock=1
    shift
fi
cmd=${1:?build|flash|monitor|token}
board=${2:-s3}
shift $(( $# >= 2 ? 2 : $# ))

case $cmd in
    build|flash) ;;
    monitor|token) [ -z "$stock" ] || die "stock takes build or flash" ;;
    *) die "unknown command $cmd (build|flash|monitor|token)" ;;
esac

port() { "$py" "$esp32/tools/muse/ports.py" "$board" "$@"; }

if [ "$cmd" = token ]; then
    p=$(port "$@")
    exec "$py" "$here/tools/sdk_token.py" "$p"
fi

if [ "$cmd" = monitor ]; then
    case $board in
        s3) dir=build-muse-waveshare-s3-175c-tamy ;;
        s3-gadget) dir=build-muse-waveshare-s3-175c-gadget-tamy ;;
        *) die "monitor knows s3 and s3-gadget; for $board run idf.py monitor yourself" ;;
    esac
    [ "${TAMY_PROBE:-}" = 1 ] && dir=$dir-probe
    [ -f "$esp32/$dir/flash_args" ] || die "no build in $esp32/$dir (tools/build.sh build $board)"
    use_idf
    p=$(port "$@")
    [ -n "${IDF_EXPORT:-}" ] && . "$IDF_EXPORT" >/dev/null 2>&1
    cd "$esp32"
    exec idf.py -B "$dir" -p "$p" monitor
fi

use_idf

if [ -n "$stock" ]; then
    remove_avatar
    exec "$esp32/tools/muse/board.sh" "$cmd" "$board" "$@"
fi

apply_patches
install_avatar
extra=$here/tamy/sdkconfig.tamygotchi
export MUSE_BUILD_SUFFIX=tamy
if [ "${TAMY_PROBE:-}" = 1 ]; then
    extra="$extra;$here/tamy/sdkconfig.probe"
    MUSE_BUILD_SUFFIX=tamy-probe
fi
export MUSE_EXTRA_DEFAULTS="$extra${MUSE_EXTRA_DEFAULTS:+;$MUSE_EXTRA_DEFAULTS}"
exec "$esp32/tools/muse/board.sh" "$cmd" "$board" "$@"
