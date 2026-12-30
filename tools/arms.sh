#!/bin/sh
# tools/arms.sh: every weapon that explodes or has effects of its own is fired in Kino, two lists in two emulators at the same time, and the logs are searched for faults. About a minute.
# VPK2=... another program for the second emulator (then with the data in build/emu-exp as it is); SWAP=1 the lists the other way round. Pictures: build/emu-play-NN.png and build/$D2-NN.png.
cd "$(dirname "$0")/.."; X="ray_gun_zm,thundergun_zm,china_lake_zm,m72_law_zm,crossbow_explosive_zm,m1911_upgraded_zm,knife_ballistic_zm"; Y="ray_gun_upgraded_zm,thundergun_upgraded_zm,china_lake_upgraded_zm,m72_law_upgraded_zm,crossbow_explosive_upgraded_zm,claymore_zm,gl_m16_upgraded_zm"
[ -z "$SWAP" ] || { Z=$X; X=$Y; Y=$Z; }; D2=emu2; [ -z "$VPK2" ] || D2=emu-exp
for d in emu-play $D2; do python3 -c "
t=3.0
while t<60: print(f'{t:.1f} {t+0.35:.2f} 128 128 128 128 200'); t+=1.1" > build/$d/ux0/data/blackops/fakepad.txt; done
if [ -z "$VPK2" ]; then DIR=emu2 FROM=3 LINES_=1 tools/play.sh ${T:-38} 0.7 "+set vita_weapon $Y" > build/arms2.txt 2>&1 & else DIR=emu-exp ASIS=1 VPK=$VPK2 FROM=3 LINES_=1 tools/play.sh ${T:-38} 0.7 "+set vita_weapon $Y" > build/arms2.txt 2>&1 & fi
DIR=emu-play FROM=3 LINES_=1 tools/play.sh ${T:-38} 0.7 "+set vita_weapon $X" > build/arms1.txt 2>&1; wait
for d in emu-play $D2; do rm -f build/$d/ux0/data/blackops/fakepad.txt; echo "== $d: $(ls build/$d-[0-9]*.png | wc -l) pictures"; command grep -a "VITA weapon\|VITA no weapon\|not drawn" build/$d/ux0/data/blackops/log.txt | cut -c1-120; command grep -a "fault\]" build/$d.log | head -3; done
