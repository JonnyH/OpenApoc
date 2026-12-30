#!/bin/sh
set -eu

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 <input.ico> <output.icns>" >&2
    exit 1
fi

INPUT_ICO="$1"
OUTPUT_ICNS="$2"

TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

ICONSET="$TMP_DIR/OpenApoc.iconset"
BASE_PNG="$TMP_DIR/base.png"
mkdir -p "$ICONSET" "$(dirname "$OUTPUT_ICNS")"

sips -s format png "$INPUT_ICO" --out "$BASE_PNG" >/dev/null

for size in 16 32 128 256 512; do
    size2x=$((size * 2))
    sips -z "$size" "$size" "$BASE_PNG" --out "$ICONSET/icon_${size}x${size}.png" >/dev/null
    sips -z "$size2x" "$size2x" "$BASE_PNG" --out "$ICONSET/icon_${size}x${size}@2x.png" >/dev/null
done

iconutil -c icns "$ICONSET" -o "$OUTPUT_ICNS"
