#!/bin/sh
# tools/mapview.sh MAP [seconds]: a multiplayer map with its picture through the eyes of a bot that plays: build/MAP-sheet.png, build/pics-MAP-NN.png, log build/log-MAP.txt
cd "$(dirname "$0")/.."; m=$1; rm -f build/pics-$m-*.png; MAP=mp_$m FRIENDS=${FRIENDS:-4} ENEMIES=${ENEMIES:-4} PICS=${PICS:-2.5} FROM=${FROM:-10} tools/mp.sh ${2:-62} "+set vita_auto autoassign smg_mp $MORE" 2>&1 | tail -1
python3 tools/where.py build/emu-mp.log | head -5; mv build/emu-mp/ux0/data/blackops/log.txt build/log-$m.txt; for p in build/emu-mp-[0-9][0-9].png; do mv $p build/pics-$m-${p#build/emu-mp-}; done; OUT=$m tools/look.sh ${COLS:-5} ${WIDE:-384} build/pics-$m-*.png
grep -a "memory with the picture" build/log-$m.txt | cut -c1-200; grep -a "VITA picture:" build/log-$m.txt | cut -c1-190 | tail -3; grep -a -i "no program\|cannot\|does not fit\|script runtime\|VITA .*missing" build/log-$m.txt | cut -c1-160 | sort | uniq -c | head
