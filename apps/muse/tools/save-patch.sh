#!/bin/bash
# Saves your edits to the SDK as one of apps/muse/patches/, on top of the ones before it.
#
#   tools/lab muse save-patch apps/muse/patches/0003-activity.patch
#
# The patch becomes: the SDK's working tree now, minus the pinned commit with
# every earlier patch (by name order) applied. Later patches' changes must not
# be in the working tree (revert them first: they'd be folded in). New files
# the SDK doesn't ignore are included. Nothing is committed in the submodule:
# the base is built in a temporary index.
set -euo pipefail
. "$(dirname "$0")/env.sh"
need_sdk
target=${1:?usage: tools/lab muse save-patch apps/muse/patches/NNNN-name.patch}
case $target in /*) ;; *) target=$PWD/$target ;; esac
[ "$(dirname "$target")" = "$app/patches" ] || die "patches live in apps/muse/patches/"

index=$(mktemp "${TMPDIR:-/tmp}/tamy-index.XXXXXX")
trap 'rm -f "$index"' EXIT
export GIT_INDEX_FILE=$index
git -C "$sdk" read-tree HEAD
for p in "$app"/patches/*.patch; do
    [ -e "$p" ] || continue
    [[ "$p" < "$target" ]] || break
    git -C "$sdk" apply --cached "$p" || die "$(basename "$p") doesn't apply to the pinned commit"
done
# New files, as intent-to-add so the diff shows them whole.
git -C "$sdk" ls-files --others --exclude-standard -z | xargs -0 -r git -C "$sdk" add -N --
git -C "$sdk" diff --abbrev=7 > "$target.new"   # the short ids the patches have, however the repo grows
[ -s "$target.new" ] || { rm -f "$target.new"; die "no changes on top of the earlier patches"; }
mv "$target.new" "$target"
echo "saved $(basename "$target"):"
git -C "$sdk" diff --stat | tail -1
