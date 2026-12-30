#!/bin/sh
# PLACE: lines for the host's fakeplace.txt.
# tools/net.sh seconds from interval [arguments for both]: two emulators in one game through the stand-in server on this Mac (net/standin.py): emu-play makes the room, emu2 joins it. PADA, PADB: scripted presses as in pad.sh. H, J: more arguments for the one that hosts, that joins.
cd "$(dirname "$0")/.."; T=$1; F=$2; I=$3; shift 3; export MAP=${MAP:-zombie_theater}; R=room$$
python3 net/standin.py > build/standin.txt 2>&1 & S=$!; for D in emu-play emu2; do E=build/$D/ux0/data/blackops; mkdir -p $E; rm -f $E/fakepad.txt $E/fakeplace.txt $E/fakeuse.txt; echo test > $E/appid.txt; echo 127.0.0.1 > $E/server.txt; cp tools/play.sh tools/play-$D.sh; done; echo Host > build/emu-play/ux0/data/blackops/name.txt; echo Guest > build/emu2/ux0/data/blackops/name.txt
[ -z "$PLACE" ] || printf "$PLACE" > build/emu-play/ux0/data/blackops/fakeplace.txt
[ -z "$PADA" ] || tools/pad.sh emu-play "$PADA"; [ -z "$PADB" ] || tools/pad.sh emu2 "$PADB"
(FROM=$F LINES_=1 DIR=emu-play tools/play-emu-play.sh $T $I "+set vita_room $R +set vita_host 2 +set bo1_expected_players 2 $H $*" > build/n1.txt 2>&1) & A=$!; (FROM=$F LINES_=1 DIR=emu2 tools/play-emu2.sh $T $I "+set vita_room $R +set vita_join 1 +set bo1_testclient 0 $J $*" > build/n2.txt 2>&1) & B=$!; wait $A $B; kill $S
for D in emu-play emu2; do E=build/$D/ux0/data/blackops; rm -f tools/play-$D.sh $E/fakepad.txt $E/fakeplace.txt $E/server.txt $E/appid.txt; echo "== $D"; grep -a "VITA join\|fault\]\|script error\|VITA stop\|VITA where\|VITA test:" $E/log.txt | cut -c1-200 | head -${SAY:-40}; OUT=$D tools/look.sh ${COLS:-3} ${WIDE:-640} build/$D-[0-9][0-9].png; done
