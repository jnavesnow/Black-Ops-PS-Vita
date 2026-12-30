#!/bin/sh
# shaders/make.sh [half seconds]: (ONLY='^m0x_v|^wrx_f': these alone) compiles shaders/list.txt with the owner's libshacccg.suprx (SHACC=path) inside an emulator of its own (build/emu-sh); the programs go to shaders/gxp, which tools/build.py puts into the game.
cd "$(dirname "$0")/.."; V="$HOME/Library/Application Support/Vita3K/Vita3K"; F=$PWD/build/emu-sh; D=$F/ux0/data/shaders; S=$HOME/vitasdk; B=build/shaders-vita; mkdir -p "$D" $B shaders/gxp "$F/ur0/data"
for d in vs0 os0 sa0 pd0 vd0 ud0 tm0 ux0/user ur0/user; do [ -e "$F/$d" ] || [ ! -e "$V/fs/$d" ] || { mkdir -p "$(dirname "$F/$d")"; cp -Rc "$V/fs/$d" "$F/$d"; }; done
[ -e "$F/ur0/data/libshacccg.suprx" ] || cp "${SHACC:-$HOME/Documents/gta3coop/shacc-installer/libshacccg.suprx}" "$F/ur0/data/"
if [ shaders/maker.c -nt $B/maker.vpk ]; then
 $S/bin/arm-vita-eabi-gcc -O2 -Wl,-q -o $B/maker.elf shaders/maker.c -lSceShaccCg_stub -lSceKernelModulemgr_stub -lm || exit 1
 $S/bin/vita-elf-create $B/maker.elf $B/maker.velf >/dev/null && $S/bin/vita-make-fself $B/maker.velf $B/eboot.bin >/dev/null && $S/bin/vita-mksfoex -s TITLE_ID=BOPS00009 "shader maker" $B/param.sfo && $S/bin/vita-pack-vpk -s $B/param.sfo -b $B/eboot.bin $B/maker.vpk || exit 1
fi
rm -f "$D"/*; cp shaders/*.cg "$D/"; grep -E "${ONLY:-.}" shaders/list.txt > "$D/list.txt"; sed -e "s|^pref-path:.*|pref-path: $F|" -e "s|^\(keyboard-[a-z0-9-]*\): .*|\1: Unbound|" "$V/config.yml" > $F.yml
/Applications/Vita3K.app/Contents/MacOS/Vita3K -c $F.yml -w "$PWD/$B/maker.vpk" > $F.log 2>&1 & P=$!
i=0; while [ $i -lt ${1:-60} ] && kill -0 $P 2>/dev/null && ! grep -a -q "^done" "$D/log.txt" 2>/dev/null; do sleep 0.5; i=$((i+1)); done; kill -9 $P 2>/dev/null; wait 2>/dev/null
cat "$D/log.txt"; grep -a -q "^done, 0 bad" "$D/log.txt" || echo "!!! A SHADER DID NOT COMPILE, its old program stays"; cp "$D"/*.gxp shaders/gxp/ 2>/dev/null; ls -la shaders/gxp | awk '{print $5,$9}'
python3 shaders/embed.py # into build/gxp.h
