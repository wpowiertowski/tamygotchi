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
