#!/bin/sh
# tools/mission.sh MISSION [seconds] [more engine arguments]: a mission of the campaign in the emulator (build/emu-sp), log build/log-MISSION.txt. Without a baked picture (build/MISSION.pak) it runs without one. PICS=5: a picture every 5 seconds from FROM (0) seconds after the first one, sheet build/MISSION-sheet.png.
cd "$(dirname "$0")/.."; export DIR=emu-sp; M=$1; T=${2:-60}; shift; shift; E=build/$DIR/ux0/data/blackops; Q=$M; X=; case $M in so_*) Q=${M##*_}; X="Common/$Q English/en_$Q";; esac; Z="$HOME/Documents/Call of Duty - Black Ops/zone"
mkdir -p "$E/gfx" "$E/snd" build/$DIR; [ -e "$E/game/localization.txt" ] || { mkdir -p "$E"; cp -Rc build/emu-play/ux0/data/blackops/game "$E/"; }
for z in Common/common English/en_common Common/$M English/en_$M $X; do n=build/zones/${z#*/}.ff; [ -f "$Z/$z.ff" ] || continue; [ -f $n ] && [ $n -nt build/pack ] || build/pack "$Z/$z.ff" $n > /dev/null; cmp -s $n "$E/game/zone/$z.ff" || cp -c $n "$E/game/zone/$z.ff"; done
for f in pak 2d fx env room; do [ ! -f build/$Q.$f ] || cmp -s build/$Q.$f "$E/gfx/$Q.$f" || cp -c build/$Q.$f "$E/gfx/"; done; [ $Q = $M ] || cmp -s build/$Q.snd "$E/snd/$Q.snd" || cp -c build/$Q.snd "$E/snd/"; [ ! -f build/sp.snd ] || cmp -s build/sp.snd "$E/snd/sp.snd" || cp -c build/sp.snd "$E/snd/"
mkdir -p "$E/gfx/spguns"; rsync -a build/sp.looks "$E/gfx/"; for g in $(cat bake/lists/$M-guns.txt 2>/dev/null); do [ ! -f build/spguns/$g.gun ] || cmp -s build/spguns/$g.gun "$E/gfx/spguns/$g.gun" || cp -c build/spguns/$g.gun "$E/gfx/spguns/"; done
mkdir -p "$E/video"; for f in build/video/*.mp4; do cmp -s $f "$E/video/${f##*/}" || cp -c $f "$E/video/"; done
P0=; [ -f build/$Q.pak ] || P0="+set vita_nopicture 1"; rm -f "$E/log.txt"
A="+set logfile 0 +set dedicated 1 +set bo1_zombies 1 +set bo1_headless 1 +set systemlink 0 +set net_port 28960 +set sv_maxclients 1 +set bo1_expected_players 1 +set bo1_lobby_chars \"0\" +set bo1_testclient 1 +set bo1_testclient_god 0 +set bo1_mod_svprof 1 +set vita_mission 1 $P0 $* +map $M"
[ ! -f "$E/fakepad.txt" ] || A="+set bo1_testclient_fight 1 $A" # the pad has the player
SINCE="VITA picture: [0-9.]* a second" LINES_=0 tools/emu.sh "$A" $T > build/$DIR.txt 2>&1 & P=$!; n=0; L=
if [ -n "$PICS" ]; then i=0; while [ $i -lt 620 ] && ! grep -a -q "VITA picture: [0-9.]* a second" "$E/log.txt" 2>/dev/null && kill -0 $P 2>/dev/null; do sleep 0.5; i=$((i+1)); done; sleep ${FROM:-0}
while kill -0 $P 2>/dev/null; do V=$(pgrep -f "build/$DIR.yml" | tail -1); W=$(build/windows | awk -v p=$V '$1==p && $4==960 {print $2}' | sort -n | tail -1); f=build/pics-$M-$(printf %02d $n).png; [ -z "$W" ] || { screencapture -x -o -l$W $f && L="$L $f"; }; n=$((n+1)); sleep $PICS; done; [ -z "$L" ] || OUT=$M tools/look.sh ${COLS:-3} ${WIDE:-1900} $L; fi
wait $P; cp "$E/log.txt" build/log-$M.txt; cp "$E/err.txt" build/log-$M-err.txt; tail -10 build/$DIR.txt | cut -c1-300; grep -a "VITA stop\|VITA memory\|script error\|ERROR" build/log-$M.txt | cut -c1-220 | tail -30
