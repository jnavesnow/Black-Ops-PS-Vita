#!/bin/sh
# tools/quit.sh A B seconds: two emulators in one match as begun from the lobby (vita_lobby 1); A, B: the second at which the host, the guest quits by START -> QUIT (0: does not); ENTRY=97: RESTART LEVEL instead
cd "$(dirname "$0")/.."; for D in emu-play emu2; do E=build/$D/ux0/data/blackops; echo "1 0 $([ $D = emu-play ] && echo 1 || echo 0) 0
Z1cabcd Host" > $E/lobby.txt; printf 'pausedmenu #'${ENTRY:-104}'\nwait 1\nkey 21\nwait 1\nkey 1\nwait 300\n' > $E/fakemenu.txt; done
H="+set vita_lobby 1 $H" J="+set vita_lobby 1 $J" PADA="$1:8" PADB="$2:8" tools/net.sh $3 14 6 > build/net.txt 2>&1; rm -f build/emu-play/ux0/data/blackops/fakemenu.txt build/emu2/ux0/data/blackops/fakemenu.txt
