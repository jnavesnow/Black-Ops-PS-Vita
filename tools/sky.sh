#!/bin/sh
# tools/sky.sh: Kino's sky from six places of the alley (build/sky-sheet.png). DIR=, VPK=, ASIS=1 as in play.sh.
cd "$(dirname "$0")/.."; export DIR=${DIR:-emu-play} MAP=zombie_theater; E=build/$DIR/ux0/data/blackops; rm -f $E/fakepad.txt; printf '4 = -1226 97 60 90 -40\n8 = -1226 97 60 270 -40\n12 = -1459 -381 60 0 -40\n16 = -1671 -455 60 90 -40\n20 = -1226 97 60 90 -80\n24 = -1226 97 60 180 -15\n' > $E/fakeuse.txt
FROM=2 LINES_=1 tools/play.sh 25 1.9 "+set bo1_testclient_fight 0" | tail -2 | cut -c1-200; rm -f $E/fakeuse.txt; OUT=sky tools/look.sh 4 480 build/$DIR-[0-9]*.png
