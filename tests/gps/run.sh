#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
out=$(mktemp -d)
# Compile the actual UART logic with simulated interrupt and DMA peripherals.
sed -n '/^static const uint8_t gpsCommands/,/^};/p; /^static const uint8_t \*gpsTx;/,/^static void GPS_HwStart(void)/{ /^static void GPS_HwStart(void)/!p; }; /^static void GPS_Configure(void)/,/^bool GPS_GetPosition(/{ /^bool GPS_GetPosition(/!p; }' App/app/gps.c >"$out/uart.inc"
cc -std=gnu11 -O1 -fsanitize=address,undefined -I"$out" -IApp tests/gps/test_last.c App/driver/crc.c -o "$out/gps"
"$out/gps"
