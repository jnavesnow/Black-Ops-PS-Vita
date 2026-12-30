#!/bin/sh
# test/gfx.sh "x y z yaw pitch;..." [seconds] ["w h"]: builds the picture's test, runs it in an emulator of its own (build/emu-gfx) at these places and leaves build/shot-NN.png. No places: only builds.
cd "$(dirname "$0")/.."; S=$HOME/vitasdk; B=build/gfxtest; V="$HOME/Library/Application Support/Vita3K/Vita3K"; F=$PWD/build/emu-gfx; D=$F/ux0/data/blackops; mkdir -p $B "$D/gfx"
python3 shaders/embed.py && $S/bin/arm-vita-eabi-g++ -std=gnu++17 -O2 -mcpu=cortex-a9 -mfpu=neon -w -ffast-math -Wl,-q -o $B/g.elf test/gfxtest.cpp vita/gfx.cpp -lSceGxm_stub -lSceDisplay_stub -lSceCtrl_stub -lScePower_stub -lm || exit 1
$S/bin/vita-elf-create $B/g.elf $B/g.velf >/dev/null && $S/bin/vita-make-fself -c $B/g.velf $B/eboot.bin >/dev/null && $S/bin/vita-mksfoex -s TITLE_ID=BOPS00008 "Black Ops picture" $B/param.sfo && $S/bin/vita-pack-vpk -s $B/param.sfo -b $B/eboot.bin $B/gfx.vpk || exit 1
[ -n "$1" ] || exit 0
for d in vs0 os0 sa0 pd0 vd0 ud0 tm0 ur0 ux0/user; do [ -e "$F/$d" ] || [ ! -e "$V/fs/$d" ] || { mkdir -p "$(dirname "$F/$d")"; cp -Rc "$V/fs/$d" "$F/$d"; }; done
cp -c build/zombie_theater.pak "$D/gfx/" 2>/dev/null || cp build/zombie_theater.pak "$D/gfx/"; rm -f "$D"/shot-*.raw "$D"/ok-* "$D/gfx.txt" build/shot-*.png "$D/size.txt"; echo "$1" | tr ';' '\n' | awk '{ print $1, $2, $3, $4, $5, $6 + 0 }' > "$D/places.txt"; [ -z "$3" ] || echo "$3" > "$D/size.txt"
sed -e "s|^pref-path:.*|pref-path: $F|" -e "s|^async-pipeline-compilation:.*|async-pipeline-compilation: false|" -e "s|^\(keyboard-[a-z0-9-]*\): .*|\1: Unbound|" "$V/config.yml" > $F.yml
/Applications/Vita3K.app/Contents/MacOS/Vita3K -c $F.yml -w "$PWD/$B/gfx.vpk" > $F.log 2>&1 & P=$!
i=0; n=0; while [ $i -lt $((${2:-40}*5)) ] && kill -0 $P 2>/dev/null && ! grep -a -q "^done\|^open" "$D/gfx.txt" 2>/dev/null; do sleep 0.2; i=$((i+1))
  if grep -a -q "^shot $n$" "$D/gfx.txt" 2>/dev/null; then W=$(build/windows | awk -v p=$P '$1==p && $4==960 {print $2}' | sort -n | tail -1); screencapture -x -o -l$W build/shot-$(printf %02d $n).png; : > "$D/ok-$n"; n=$((n+1)); fi; done; kill -9 $P 2>/dev/null; wait 2>/dev/null
grep -av "^shot" "$D/gfx.txt"; ls build/shot-*.png 2>/dev/null | tr "\n" " "
