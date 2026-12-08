# Lab-wide shell helpers for tools/lab and every apps/*/app.sh. Source it,
# don't run it. App-specific helpers live in the app (apps/muse/tools/env.sh).
#
# Overridable:
#   LAB_IDF          ESP-IDF v6.0.3 checkout (default ~/Developer/esp/esp-idf-v6;
#                    TAMY_IDF is still accepted for it)
#   IDF_TOOLS_PATH   ESP-IDF's tools (default ~/Developer/esp/espressif)

here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

# Toolchains live under ~/Developer, not ~/ (tools/lab setup idf).
LAB_IDF=${LAB_IDF:-${TAMY_IDF:-$HOME/Developer/esp/esp-idf-v6}}
export IDF_TOOLS_PATH=${IDF_TOOLS_PATH:-$HOME/Developer/esp/espressif}

# Host Python for our tools: the repo's venv (tools/lab setup) when present.
py=python3
[ -x "$here/.venv/bin/python3" ] && py=$here/.venv/bin/python3

die() { echo "$(basename "$0"): $*" >&2; exit 1; }

# Our ESP-IDF, unless one is already active or chosen: sets IDF_EXPORT, which
# the Muse SDK's board.sh sources, and which idf apps source themselves.
use_idf() {
    if [ -z "${IDF_EXPORT:-}" ] && ! command -v idf.py >/dev/null 2>&1; then
        [ -f "$LAB_IDF/export.sh" ] || die "no ESP-IDF at $LAB_IDF (tools/lab setup idf, or set LAB_IDF)"
        export IDF_EXPORT=$LAB_IDF/export.sh
    fi
}

# Runs a command with ESP-IDF's environment (its Python has esptool).
with_idf() {
    use_idf
    (
        if [ -n "${IDF_EXPORT:-}" ]; then
            # shellcheck source=/dev/null
            . "$IDF_EXPORT" >/dev/null 2>&1
        fi
        "$@"
    )
}

# The board's port: the one given, else the only USB serial port there is.
board_port() {
    if [ -n "${1:-}" ]; then
        echo "$1"
        return
    fi
    local ports=() p
    for p in /dev/cu.usbmodem* /dev/ttyACM*; do
        [ -e "$p" ] && ports+=("$p")
    done
    [ ${#ports[@]} -eq 1 ] || die "found ${#ports[@]} USB serial ports: name the board's"
    echo "${ports[0]}"
}

# Before a flash (docs/FLASH_MAP.md): each app owns the whole flash. Without
# --wipe, the same app is flashed over (its data kept), an erased board is
# just flashed, and another app on the board is refused. With --wipe, the
# whole flash is erased first, whatever it holds.
#   lab_switch_guard PORT PROJECT WIPE(0|1)
lab_switch_guard() {
    local port=$1 want=$2 wipe=$3 have
    have=$(with_idf python "$here/tools/board_app.py" "$port") || die "couldn't read the board on $port"
    if [ "$wipe" != 1 ]; then
        if [ -z "$have" ]; then
            echo "the board holds no app: flashing $want"
            return 0
        fi
        if [ "$have" = "$want" ]; then
            echo "the board holds $have: flashing over it, its data kept"
            return 0
        fi
        die "the board holds '$have', not '$want'. Each app owns the whole flash, so switching
erases all of it first: '$have''s data (for Muse: its SDK token, pairing and Wi-Fi) goes.
Flash again with --wipe to switch (docs/FLASH_MAP.md)."
    fi
    echo "the board holds ${have:-no app}: erasing the whole flash for $want"
    with_idf python -m esptool --chip esp32s3 -p "$port" --before default-reset --after no-reset erase-flash ||
        die "the erase failed: the board may hold neither app; flash again with --wipe"
}
