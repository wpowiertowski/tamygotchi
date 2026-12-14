#!/bin/bash
# sleepcast: the lab's ESP-IDF commands (tools/lib/idf_app.sh), plus `test`,
# the host tests under ASan and UBSan, and `stories`, which packs a folder of
# audio and writes it to the board. `tools/lab sleepcast help` lists them.
. "$(dirname "$0")/../../tools/lib/idf_app.sh"

# Each tests/*_test.c against main/'s plain-C modules (no ESP-IDF headers),
# and the tests of the shared component it uses.
sc_test() {
    local out=$here/build/sleepcast-tests pmu=$here/components/lab_pmu t name
    mkdir -p "$out"
    for t in "$app_dir"/tests/*_test.c "$pmu"/tests/*_test.c; do
        name=$(basename "$t" .c)
        cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
            -I "$app_dir/main" -I "$pmu/include" "$t" "$app_dir/main/sc_state.c" "$app_dir/main/sc_moon.c" "$app_dir/main/sc_pick.c" -lm -o "$out/$name"
        "$out/$name"
    done
}

# stories DIR [port] [--pack-only]: every audio file in DIR re-encoded for the
# board (tools/pack_stories.py), packed into a LittleFS image and written to
# the `stories` partition, replacing the stories there. Only onto a board that
# holds sleepcast: the image is that app's data (docs/FLASH_MAP.md).
sc_stories() {
    local dir='' port='' pack_only=0 a out=$here/build/sleepcast-pack offset have
    for a in "$@"; do
        case $a in
            --pack-only) pack_only=1 ;;
            *) if [ -z "$dir" ]; then dir=$a; else port=$a; fi ;;
        esac
    done
    [ -n "$dir" ] || die "usage: tools/lab sleepcast stories DIR [port] [--pack-only]"
    [ -d "$dir" ] || die "$dir: not a folder"
    "$py" "$app_dir/tools/pack_stories.py" "$dir" "$out"
    [ "$pack_only" = 1 ] && return 0
    offset=$(awk -F, '$1 ~ /^stories[ \t]*$/ { gsub(/[ \t]/, "", $4); print $4 }' "$app_dir/partitions.csv")
    [ -n "$offset" ] || die "no stories partition in partitions.csv"
    port=$(board_port "$port")
    have=$(with_idf python "$here/tools/board_app.py" "$port") || die "couldn't read the board on $port"
    [ "$have" = "${APP_PROJECT:-$APP_NAME}" ] ||
        die "the board holds '${have:-no app}', not sleepcast: flash it first (tools/lab sleepcast flash)"
    echo "writing the stories at $offset"
    with_idf python -m esptool --chip esp32s3 -p "$port" --before default-reset --after watchdog-reset \
        write-flash "$offset" "$out/stories.bin"
}

# --no-touch, on any command: the touch-off build (sdkconfig.no-touch on top
# of sdkconfig.defaults: only BOOT plays, the touch controller asleep), in
# build/sleepcast-no-touch/, so the two builds never mix.
args=()
for a in "$@"; do
    if [ "$a" = --no-touch ]; then
        bdir=$here/build/sleepcast-no-touch
        IDF_APP_DEFAULTS="sdkconfig.defaults;sdkconfig.no-touch"
    else
        args+=("$a")
    fi
done
set -- ${args[@]+"${args[@]}"}

case ${1:-help} in
    test) sc_test ;;
    stories) shift; sc_stories "$@" ;;
    help|-h|--help)
        idf_app_main help
        echo
        echo "  --no-touch         with build, flash, monitor, size, clean: the touch-off build"
        echo "                     (only BOOT plays a story and brings the moon; the touch"
        echo "                     controller sleeps), in build/sleepcast-no-touch/"
        echo "  test               host tests (tests/*_test.c) under ASan and UBSan"
        echo "  stories DIR [port] [--pack-only]"
        echo "                     every audio file in DIR (any format ffmpeg reads) as MP3 for the"
        echo "                     board, written to its stories partition (replacing what's there);"
        echo "                     --pack-only stops at build/sleepcast-pack/"
        ;;
    *) idf_app_main "$@" ;;
esac
