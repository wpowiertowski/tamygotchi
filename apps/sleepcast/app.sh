#!/bin/bash
# sleepcast: the lab's ESP-IDF commands (tools/lib/idf_app.sh), plus `test`,
# the host tests under ASan and UBSan. `tools/lab sleepcast help` lists them.
. "$(dirname "$0")/../../tools/lib/idf_app.sh"

# Each tests/*_test.c against main/'s plain-C modules (no ESP-IDF headers).
sc_test() {
    local out=$here/build/sleepcast-tests t name
    mkdir -p "$out"
    for t in "$app_dir"/tests/*_test.c; do
        name=$(basename "$t" .c)
        cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
            -I "$app_dir/main" "$t" "$app_dir/main/sc_state.c" "$app_dir/main/sc_moon.c" -lm -o "$out/$name"
        "$out/$name"
    done
}

case ${1:-help} in
    test) sc_test ;;
    help|-h|--help)
        idf_app_main help
        echo
        echo "  test               host tests (tests/*_test.c) under ASan and UBSan"
        ;;
    *) idf_app_main "$@" ;;
esac
