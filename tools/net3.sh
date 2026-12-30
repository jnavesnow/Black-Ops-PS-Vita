#!/bin/sh
# tools/net3.sh seconds from interval [arguments for all]: three emulators in one game through the stand-in server: emu-play hosts, emu2 and emu3 join. H, J: more arguments for the host, for the others. PADA, PADB, PADC as in pad.sh.
cd "$(dirname "$0")/.."; T=$1; F=$2; I=$3; shift 3; export MAP=${MAP:-zombie_theater}; R=room$$; ALL="emu-play emu2 emu3"
python3 net/standin.py > build/standin.txt 2>&1 & S=$!; n=0; PIDS=; for D in $ALL; do E=build/$D/ux0/data/blackops; mkdir -p $E; rm -f $E/fakepad.txt $E/fakeplace.txt $E/fakeuse.txt $E/fakemenu.txt; echo test > $E/appid.txt; echo 127.0.0.1 > $E/server.txt; echo "Player $((n+1))" > $E/name.txt; cp tools/play.sh tools/play-$D.sh
  case $n in 0) P=$PADA; A="+set vita_host 3 +set bo1_expected_players 3 $H";; 1) P=$PADB; A="+set vita_join 1 +set bo1_testclient 0 $J";; 2) P=$PADC; A="+set vita_join 1 +set bo1_testclient 0 $J";; esac; [ -z "$P" ] || tools/pad.sh $D "$P"
  (FROM=$F LINES_=1 DIR=$D tools/play-$D.sh $T $I "+set vita_room $R $A $*" > build/n$n.txt 2>&1) & PIDS="$PIDS $!"; n=$((n+1)); done; wait $PIDS; kill $S
for D in $ALL; do E=build/$D/ux0/data/blackops; rm -f tools/play-$D.sh $E/fakepad.txt $E/server.txt $E/appid.txt; done
