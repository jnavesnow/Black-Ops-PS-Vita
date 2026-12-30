#!/bin/sh
# tools/b.sh: builds; only the last line and the mistakes. Fails when the build does.
cd "$(dirname "$0")/.."; python3 tools/build.py "$@" > build/b.txt 2>&1; tail -1 build/b.txt | cut -c1-200; ! grep -E "error:|undefined reference|multiple definition" build/b.txt | cut -c1-260 | head -${N:-20} | grep .
