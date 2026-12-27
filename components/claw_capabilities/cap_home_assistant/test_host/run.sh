#!/bin/sh
# Host test for cap_home_assistant.c against canned Home Assistant answers. Usage: IDF_PATH=... ./run.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for h in claw_cap esp_crt_bundle esp_err esp_http_client esp_log; do echo > "$out/$h.h"; done
mkdir "$out/freertos"
echo > "$out/freertos/FreeRTOS.h"
echo > "$out/freertos/task.h"
cc -g -Wall -Wno-unused-function -fsanitize=address,undefined -D_GNU_SOURCE -I"$out" -I"$here/../include" \
    -I"$IDF_PATH/components/json/cJSON" "$here/test_cap_home_assistant.c" "$IDF_PATH/components/json/cJSON/cJSON.c" \
    -lm -o "$out/test"
"$out/test"
