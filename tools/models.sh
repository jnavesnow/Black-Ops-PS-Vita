#!/bin/sh
# tools/models.sh [seconds]: which models the running game can show, for the baker: plays $MAP (zombie_theater) in the emulator with "vita_models" and adds what the log names to bake/lists/<map>.txt (all of them),
# <map>-hide.txt (parts that a gun leaves out) and <map>-guns.txt (hands and guns of the first person; the four players' arms were added by hand). Nothing is ever taken out. Then: build/bake <map> build/<map>.pak
cd "$(dirname "$0")/.."; M=${MAP:-zombie_theater}; export DIR=${DIR:-emu2} MAP=$M; tools/play.sh ${1:-40} 30 "+set vita_models 1 +set mutator_quickStart 1 +set bo1_testclient_round 5" > /dev/null
L=build/$DIR/ux0/data/blackops/log.txt; B=bake/lists/$M; touch $B.txt $B-hide.txt $B-guns.txt
grep -a "^VITA model " $L | awk '{print $4, $3, $6}' | cat $B.txt - | awk '!was[$1]++' | LC_ALL=C sort > $B.new; grep -a "^VITA hide " $L | cut -d' ' -f3- | cat $B-hide.txt - | awk '!was[$0]++' | LC_ALL=C sort > $B-hide.new
grep -a "^VITA gun \|^VITA hands " $L | awk '{print $NF}' | cat $B-guns.txt - | awk '!was[$1]++' | LC_ALL=C sort > $B-guns.new
for f in "" -hide -guns; do diff $B$f.txt $B$f.new | grep "^>"; mv $B$f.new $B$f.txt; done; wc -l $B*.txt
