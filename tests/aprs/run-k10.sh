#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
export ASAN_OPTIONS=detect_leaks=0
python3 tests/aprs/run.py
sh tests/aprs/view/run-view-tests.sh
out=$(mktemp -d)
cc -std=gnu11 -fsanitize=address,undefined -O1 -IApp -IApp/app/aprs tests/aprs/test_beacon.c App/app/aprs/aprs_core.c App/driver/crc.c -o "$out/beacon"
"$out/beacon"
cc -std=gnu11 -fsanitize=address,undefined -g -O1 -DENABLE_GOGUFW_APRS_CORE -DENABLE_FEAT_F4HWN -DENABLE_FEAT_F4HWN_OVERLAY_APPS -DENABLE_FEAT_F4HWN_FW_ASSETS -DENABLE_SMALL_BOLD -DAPRS_STORE_HOST_TEST -Itests/aprs/stubs -IApp -IApp/app/aprs tests/aprs/test_ui.c App/app/aprs/aprs_{core,log,store}.c App/app/text_input.c App/driver/crc.c -o "$out/ui"
"$out/ui"
python3 tests/aprs/verify_k10.py
