# The commands every plain ESP-IDF app in the lab gets (APP_KIND=idf). An
# app's app.sh is just:
#
#   #!/bin/bash
#   . "$(dirname "$0")/../../tools/lib/idf_app.sh"
#   idf_app_main "$@"
#
# Each command runs idf.py on apps/<name> with its build, and the sdkconfig
# generated from sdkconfig.defaults, in build/<name>/ at the repo root, so
# nothing generated lands in the app's directory except managed_components/
# (ignored) and dependencies.lock (committed). ESP-IDF comes from LAB_IDF
# unless one is already active.
#
# A build variant: an app.sh may point bdir elsewhere and set IDF_APP_DEFAULTS
# to its sdkconfig defaults files (";"-separated, relative to the app), e.g.
# "sdkconfig.defaults;sdkconfig.no-touch" (apps/sleepcast/app.sh).
set -euo pipefail
. "$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/env.sh"

app_dir=$(cd "$(dirname "$0")" && pwd)
# shellcheck source=/dev/null
. "$app_dir/app.env"
bdir=$here/build/$APP_NAME

idf_app_usage() {
    cat <<EOF
tools/lab $APP_NAME <command>    ($APP_DESC)

  build              build/$APP_NAME/ (sdkconfig there too)
  flash   [port] [--wipe]
                     the bootloader, partition table and app; port found when left out.
                     --wipe erases the whole flash first; switching from another app
                     needs it (each app owns the flash: docs/FLASH_MAP.md)
  monitor [port]     idf.py monitor (Ctrl-] quits)
  menuconfig         edits build/$APP_NAME/sdkconfig; copy what to keep into sdkconfig.defaults
  size               idf.py size
  clean              removes build/$APP_NAME/
  setup              nothing to set up (tools/lab setup runs it for every app)

Flashing over the same app keeps its data (NVS, its data partitions). Switching
from another app wipes the board: ask the owner first.
EOF
}

idf() {
    use_idf
    if [ -n "${IDF_EXPORT:-}" ]; then
        # shellcheck source=/dev/null
        . "$IDF_EXPORT" >/dev/null 2>&1
    fi
    command -v idf.py >/dev/null 2>&1 || die "idf.py not found after activating ESP-IDF"
    mkdir -p "$bdir"
    local defaults=()
    [ -n "${IDF_APP_DEFAULTS:-}" ] && defaults=(-D "SDKCONFIG_DEFAULTS=$IDF_APP_DEFAULTS")
    idf.py -C "$app_dir" -B "$bdir" -D SDKCONFIG="$bdir/sdkconfig" -D IDF_TARGET="$APP_TARGET" \
        ${defaults[@]+"${defaults[@]}"} "$@"
}

idf_app_main() {
    local cmd=${1:-help}
    [ $# -gt 0 ] && shift
    case $cmd in
        help|-h|--help) idf_app_usage ;;
        setup) ;;
        build) idf build ;;
        flash)
            local port='' wipe=0 a
            for a in "$@"; do
                case $a in --wipe) wipe=1 ;; *) port=$a ;; esac
            done
            port=$(board_port "$port")
            lab_switch_guard "$port" "${APP_PROJECT:-$APP_NAME}" "$wipe"
            idf -p "$port" flash
            ;;
        monitor) idf ${1:+-p "$1"} monitor ;;
        menuconfig) idf menuconfig ;;
        size) idf size ;;
        clean)
            [ -n "$APP_NAME" ] || die "app.env has no APP_NAME"
            rm -rf "$bdir"
            echo "removed ${bdir#"$here"/}"
            ;;
        *) idf_app_usage >&2; die "unknown command: $cmd" ;;
    esac
}
