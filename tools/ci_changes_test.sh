#!/bin/bash
# tools/ci_changes.sh against example changes; CI runs it before trusting it.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
fails=0

all_apps=$("$here/tools/lab" list --ci-json)
all_tests='["sleepcast"]'   # the CI apps with tests/; update when another gets some
# Every build, variants included (APP_CI_VARIANTS); update when apps change.
t='{"app":"_template","flags":"","dir":"_template"}'
sc='{"app":"sleepcast","flags":"","dir":"sleepcast"},{"app":"sleepcast","flags":"--no-touch","dir":"sleepcast-no-touch"}'
all_builds="[$t,$sc]"

check() {   # check NAME EXPECTED [--all] < paths
    local name=$1 want=$2 got
    shift 2
    got=$("$here/tools/ci_changes.sh" "$@" | tr '\n' ' ')
    if [ "$got" != "$want " ]; then
        echo "FAIL $name: got '$got', want '$want'"
        fails=$((fails + 1))
    fi
}
none='muse=false apps=[] builds=[] tests=[]'
everything="muse=true apps=$all_apps builds=$all_builds tests=$all_tests"

check "nothing"            "$none" < /dev/null
check "docs only"          "$none" <<< $'README.md\ndocs/KNOWLEDGE_BASE.md\napps/sleepcast/DESIGN.md\napps/muse/README.md'
check "sleepcast"          "muse=false apps=[\"sleepcast\"] builds=[$sc] tests=[\"sleepcast\"]" <<< $'apps/sleepcast/main/main.c\napps/sleepcast/README.md'
check "sleepcast twice"    "muse=false apps=[\"sleepcast\"] builds=[$sc] tests=[\"sleepcast\"]" <<< $'apps/sleepcast/main/a.c\napps/sleepcast/tools/pack_stories.py'
check "template"           "muse=false apps=[\"_template\"] builds=[$t] tests=[]" <<< 'apps/_template/main/main.c'
check "muse app"           'muse=true apps=[] builds=[] tests=[]' <<< 'apps/muse/avatar/muse_pixel.c'
check "muse sdk pin"       'muse=true apps=[] builds=[] tests=[]' <<< 'third_party/muse-gadget-sdk'
check "gitmodules"         'muse=true apps=[] builds=[] tests=[]' <<< '.gitmodules'
check "muse and sleepcast" "muse=true apps=[\"sleepcast\"] builds=[$sc] tests=[\"sleepcast\"]" <<< $'apps/muse/app.sh\napps/sleepcast/app.sh'
check "an app CI skips"    "$none" <<< 'apps/no-such-app/main.c'
check "lab tools"          "$everything" <<< 'tools/lab'
check "lab library"        "$everything" <<< $'apps/sleepcast/main/main.c\ntools/lib/idf_app.sh'
check "components"         "$everything" <<< 'components/lab_board/board.c'
check "workflow"           "$everything" <<< '.github/workflows/firmware.yml'
check "requirements"       "$everything" <<< 'requirements.txt'
check "unknown path"       "$everything" <<< '.gitignore'
check "--all"              "$everything" --all < /dev/null

if [ $fails -gt 0 ]; then
    echo "ci_changes_test: $fails failed"
    exit 1
fi
echo "ci_changes_test: ok"
