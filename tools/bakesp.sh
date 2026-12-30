#!/bin/sh
# tools/bakesp.sh MISSION...: unpacks the zones of these missions (build/kbz, 200 MB each, taken away again with DROP=1) and prepares sky, reflections, effects, the picture, the guns (build/guns) and the display; the log of each in build/bake-MISSION.txt
cd "$(dirname "$0")/.."; Z="$HOME/Documents/Call of Duty - Black Ops/zone"
for m in "$@"; do t=$(date +%s); [ -f build/kbz/$m.kbz ] || build/account "$Z/Common/$m.ff" build/kbz/$m.kbz > build/x/account-$m.txt 2>&1; [ -f build/kbz/en_$m.kbz ] || build/account "$Z/English/en_$m.ff" build/kbz/en_$m.kbz > /dev/null 2>&1
{ build/bake fx $m && { build/env $m build/$m.env || rm -f build/$m.env; } && build/bake $m build/$m.pak && build/bake guns $m && build/bake 2d $m build/$m.2d; } > build/bake-$m.txt 2>&1; echo "$m: $? in $(($(date +%s)-t)) s, $(ls -la build/$m.pak build/$m.env build/$m.fx 2>/dev/null | awk '{printf "%.1f ", $5/1e6}') MB"; [ -z "$DROP" ] || rm -f build/kbz/$m.kbz; done
