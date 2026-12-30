#!/bin/sh
# tools/two.sh seconds interval "plan A" "plan B" [engine arguments]: two emulators at once (emu-play, emu2), each with its own fakeuse.txt; sheets build/l1-sheet.png and build/l2-sheet.png. MAP as in play.sh.
cd "$(dirname "$0")/.."; export MAP=${MAP:-zombie_pentagon} FROM=${FROM:-0} LINES_=1; A=build/emu-play/ux0/data/blackops; B=build/emu2/ux0/data/blackops; T=$1; I=$2; rm -f $A/fakeplace.txt $B/fakeplace.txt $A/fakepad.txt $B/fakepad.txt build/l1-sheet.png build/l2-sheet.png; printf "$3" > $A/fakeuse.txt; printf "$4" > $B/fakeuse.txt; X="$5"
(DIR=emu-play tools/play.sh $T $I "$X $A1" > build/r1.txt 2>&1) & (ASIS=$ASIS2 DIR=emu2 tools/play.sh $T $I "$X $A2" > build/r2.txt 2>&1) & wait
for E in $A $B; do echo "== $E"; grep -a "VITA test \|VITA no \|VITA thief\|fault\]\|script error" $E/log.txt | grep -a -v "default_pandora_show_fun\|round_start: type" | cut -c1-150; rm -f $E/fakeuse.txt; done
OUT=l1 tools/look.sh ${COLS:-4} ${WIDE:-480} build/emu-play-[0-9]*.png; OUT=l2 tools/look.sh ${COLS:-4} ${WIDE:-480} build/emu2-[0-9]*.png
