#!/bin/sh
# tools/count.sh [keep]: runs the counting build (tools/build.py --count) on Kino and Five side by side, 24 zombies each, about a minute; build/{play,load}-{kino,five}.profdata, build/log-count-{kino,five}.txt. "keep" makes the four together the profile the normal build uses.
cd "$(dirname "$0")/.."
one() { E=build/$2/ux0/data/blackops; rm -f $E/count-*.profraw
DIR=$2 MAP=$3 VPK=build/count/blackops.vpk LINES_=1 UNTIL="VITA stop" tools/kino.sh 95 "+set mutator_quickStart 1 +set bo1_testclient_round 20" > build/count-$1.txt; cp $E/log.txt build/log-count-$1.txt
[ -f $E/count-play.profraw ] || { echo "$1: no counts"; tail -5 build/count-$1.txt; return 1; }
for k in load play; do xcrun llvm-profdata merge -o build/$k-$1.profdata $E/count-$k.profraw || return 1; done; grep -a "VITA test" build/log-count-$1.txt | tail -1; }
one kino emu zombie_theater & a=$!; one five emu2 zombie_pentagon & b=$!; wait $a || exit 1; wait $b || exit 1
[ "$1" != keep ] || xcrun llvm-profdata merge -weighted-input=4,build/play-kino.profdata -weighted-input=4,build/play-five.profdata -weighted-input=1,build/load-kino.profdata -weighted-input=1,build/load-five.profdata -o tools/kino.profdata
