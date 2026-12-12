#!/bin/bash
# Which CI jobs a change needs (.github/workflows/firmware.yml). The changed
# paths come on stdin, one a line; it prints GitHub outputs:
#   muse=true|false   the Muse jobs (Tamy's avatar, the SDK build)
#   apps=[...]        the ESP-IDF apps to build (of `tools/lab list --ci-json`)
#   builds=[...]      their builds, for the build matrix: {app, flags, dir} for
#                     the usual build, and one more per variant the app's
#                     app.env lists in APP_CI_VARIANTS (variant v: built with
#                     `tools/lab <app> build --v`, in build/<app>-v/)
#   tests=[...]       of those, the ones with host tests (apps/<app>/tests/)
#
# The rules, path by path:
#   *.md anywhere                         nothing: docs (a markdown-only change
#                                         doesn't start CI at all)
#   apps/muse/, third_party/, .gitmodules Muse
#   apps/<app>/                           that app, if CI builds it
#   anything else                         everything: tools/, components/,
#                                         .github/, requirements.txt are shared,
#                                         and a path not named here is unknown
#
#   tools/ci_changes.sh [--all] < paths
# --all: everything, whatever changed (a push with no base, a manual run).
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)

all=0
[ "${1:-}" = --all ] && all=1
ci_apps=$("$here/tools/lab" list --ci-json | tr -d '[]"' | tr ',' ' ')
muse=0
want=' '   # the apps changed, space-separated

if [ $all = 0 ]; then
    while IFS= read -r p; do
        case $p in
            '' | *.md) ;;
            apps/muse/* | third_party/* | .gitmodules) muse=1 ;;
            apps/*/*)
                a=${p#apps/}
                a=${a%%/*}
                [[ " $ci_apps " == *" $a "* && $want != *" $a "* ]] && want="$want$a "
                ;;
            *) all=1 ;;
        esac
    done
fi
if [ $all = 1 ]; then
    muse=1
    want=" $ci_apps "
fi

json() {   # the CI apps in $1, in the list's order, as a JSON array
    local out='' a
    for a in $ci_apps; do
        [[ $1 == *" $a "* ]] && out="$out,\"$a\""
    done
    printf '[%s]' "${out#,}"
}
builds() {   # the builds of the CI apps in $1, variants after each app's usual one
    local out='' a v
    for a in $ci_apps; do
        [[ $1 == *" $a "* ]] || continue
        out="$out,{\"app\":\"$a\",\"flags\":\"\",\"dir\":\"$a\"}"
        for v in $( (. "$here/apps/$a/app.env" && printf '%s' "${APP_CI_VARIANTS:-}") ); do
            out="$out,{\"app\":\"$a\",\"flags\":\"--$v\",\"dir\":\"$a-$v\"}"
        done
    done
    printf '[%s]' "${out#,}"
}
tested=' '
for a in $want; do
    [ -d "$here/apps/$a/tests" ] && tested="$tested$a "
done
echo "muse=$([ $muse = 1 ] && echo true || echo false)"
echo "apps=$(json "$want")"
echo "builds=$(builds "$want")"
echo "tests=$(json "$tested")"
