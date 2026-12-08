# The Muse app's shell helpers: the SDK's paths, our patches, Tamy's avatar.
# Sources the lab's tools/env.sh first. Source it, don't run it.
#
# Overridable:
#   MUSE_SDK         SDK checkout (default third_party/muse-gadget-sdk)

. "$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../tools" && pwd)/env.sh"

app=$here/apps/muse
sdk=${MUSE_SDK:-$here/third_party/muse-gadget-sdk}
esp32=$sdk/esp32
avatar_dir=$esp32/components/muse/avatar

need_sdk() {
    [ -f "$esp32/tools/muse/board.sh" ] || die "no Muse SDK at $sdk (tools/lab setup, or set MUSE_SDK)"
}

# Applies apps/muse/patches/*.patch to the SDK, each once. A patch that
# neither applies nor is already in place means upstream moved: rebase it.
apply_patches() {
    local p patches=("$app"/patches/*.patch)
    [ -e "${patches[0]}" ] || return 0
    # The whole stack in place: the last patch comes out cleanly. (Checking
    # each one alone fails when a later patch edits next to an earlier one's
    # lines: the earlier one no longer reverses on its own.)
    git -C "$sdk" apply --reverse --check "${patches[${#patches[@]}-1]}" 2>/dev/null && return 0
    for p in "${patches[@]}"; do
        [ -e "$p" ] || continue
        if git -C "$sdk" apply --check "$p" 2>/dev/null; then
            git -C "$sdk" apply "$p"
            echo "applied $(basename "$p")"
        elif ! git -C "$sdk" apply --reverse --check "$p" 2>/dev/null; then
            die "$(basename "$p") doesn't apply to the SDK at $(git -C "$sdk" rev-parse --short HEAD); rebase it"
        fi
    done
}

# Takes our applied patches back out of the SDK, last first, leaving upstream's
# files as they were. Patches that aren't applied are skipped.
revert_patches() {
    local p patches=("$app"/patches/*.patch) i
    for (( i=${#patches[@]}-1; i>=0; i-- )); do
        p=${patches[i]}
        [ -e "$p" ] || continue
        if git -C "$sdk" apply --reverse --check "$p" 2>/dev/null; then
            git -C "$sdk" apply --reverse "$p"
            echo "reverted $(basename "$p")"
        fi
    done
}

# Installs Tamy as the SDK's custom avatar (a directory upstream gitignores).
# The firmware, the simulator and make_gifs.py all pick it up from there.
install_avatar() {
    mkdir -p "$avatar_dir"
    if ! cmp -s "$app/avatar/muse_pixel.c" "$avatar_dir/muse_pixel.c"; then
        cp "$app/avatar/muse_pixel.c" "$avatar_dir/muse_pixel.c"
        echo "installed Tamy avatar"
    fi
}

# Removes the installed copy, for stock builds. Refuses if it isn't ours
# (someone edited it in place: copy the change back to apps/muse/avatar first).
remove_avatar() {
    [ -f "$avatar_dir/muse_pixel.c" ] || return 0
    cmp -s "$app/avatar/muse_pixel.c" "$avatar_dir/muse_pixel.c" ||
        die "$avatar_dir/muse_pixel.c differs from apps/muse/avatar/muse_pixel.c; move your edits to apps/muse/avatar first"
    rm "$avatar_dir/muse_pixel.c"
    echo "removed Tamy avatar (stock build)"
}
