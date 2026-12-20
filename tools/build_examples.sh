#!/bin/sh
# Compiles every example of the Crixel library for esp32dev with PlatformIO.
# Usage: tools/build_examples.sh [board]
set -e
LIB="$(cd "$(dirname "$0")/.." && pwd)"
BOARD="${1:-esp32dev}"
PLATFORM="https://github.com/pioarduino/platform-espressif32/releases/download/53.03.13/platform-espressif32.zip"

fail=0
for ex in "$LIB"/examples/*/; do
    name=$(basename "$ex")
    printf '%-20s ' "$name"
    if out=$(pio ci "$ex$name.ino" --lib="$LIB" --board="$BOARD" \
        --project-option="platform=$PLATFORM" --project-option="build_flags=-Wall -Wextra" 2>&1); then
        warn=$(printf '%s\n' "$out" | grep -E "Crixel|examples" | grep -c "warning:" || true)
        echo "ok  ($(printf '%s\n' "$out" | grep -E '^(RAM|Flash):' | tr -s ' ' | tr '\n' ' ')) warnings in lib/example: $warn"
    else
        echo "FAILED"
        printf '%s\n' "$out" | grep -E "error|Error" | head -20
        fail=1
    fi
done
exit $fail
