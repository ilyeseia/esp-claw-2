#!/bin/sh
# Host test for the sender check in cap_im_tg.c. Usage: IDF_PATH=... ./run.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# The real functions, cut out of the source so the test needs no FreeRTOS or HTTP stubs.
awk '/^static void cap_im_tg_handle_update\(/,/^}/; /^esp_err_t cap_im_tg_set_allowed_user\(/,/^}/' \
    "$here/../src/cap_im_tg.c" > "$out/cap_im_tg_cut.inc"
cc -g -Wall -fsanitize=address,undefined -I"$out" -I"$IDF_PATH/components/json/cJSON" \
    "$here/test_cap_im_tg_sender.c" "$IDF_PATH/components/json/cJSON/cJSON.c" -lm -o "$out/test"
"$out/test"
