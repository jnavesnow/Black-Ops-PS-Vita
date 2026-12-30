#!/bin/sh
# tools/look.sh columns width pictures...: one sheet of the pictures, all at the same width, in build/sheet.png (OUT=x: build/x-sheet.png) (the pictures stay as they are)
cd "$(dirname "$0")/.."; C=$1; W=$2; shift 2; K=build/look${OUT:+-$OUT}; rm -rf $K; mkdir -p $K; L=""; for p in "$@"; do [ -f "$p" ] && sips -Z "$W" "$p" --out "$K/$(basename "$p")" >/dev/null 2>&1 && L="$L $K/$(basename "$p")"; done; python3 tools/sheet.py build/${OUT:+$OUT-}sheet.png "$C" $L
