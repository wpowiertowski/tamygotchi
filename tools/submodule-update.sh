#!/bin/bash
# `git submodule update` for the Muse SDK: the pinned commit with
# tamy/patches/*.patch applied in the working tree. The patches stay local:
# they are never committed to the submodule, so its pin is upstream's commit.
#
# tools/setup.sh configures it for this clone (git won't take a command from
# .gitmodules):
#   git config submodule.third_party/muse-gadget-sdk.update '!<repo>/tools/submodule-update.sh'
# git then runs it inside the submodule, with the commit the superproject
# records, in place of its own checkout. tools/build.sh still applies the
# patches before every build, for clones set up without tools/setup.sh (and CI).
set -euo pipefail
sha=${1:?usage: submodule-update.sh <commit>}
. "$(dirname "$0")/env.sh"

# Out with the patches first: a new pin may change the files they touch, and
# git's checkout refuses to overwrite local edits.
revert_patches
git -C "$sdk" checkout -q --detach "$sha"
apply_patches
