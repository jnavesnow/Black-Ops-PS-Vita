#!/bin/sh
# tools/bakemaps.sh MAP... (effects first: the level takes the list of their models): everything the Mac prepares for these multiplayer maps (level, sky and reflections, effects); the log of each in build/bake-MAP.txt
cd "$(dirname "$0")/.."; for m in "$@"; do t=$(date +%s); { build/bake fx $m && build/env $m build/$m.env && build/bake $m build/$m.pak; } > build/bake-$m.txt 2>&1; echo "$m: $? in $(($(date +%s)-t)) s, $(ls -la build/$m.pak build/$m.env build/$m.fx 2>/dev/null | awk '{printf "%.1f ", $5/1e6}') MB"; done
