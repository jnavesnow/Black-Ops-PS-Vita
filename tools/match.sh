#!/bin/sh
# tools/match.sh NAME [seconds] [more arguments]: a match as the menus start it, with the settings they left behind (build/$DIR/.../match.txt), without going through them. MAP=mp_mountain. The rest as tools/front.sh.
cd "$(dirname "$0")/.."; N=$1; T=${2:-45}; shift; shift; M=${MAP:-mp_mountain}
E=build/${DIR:-emu-mp}/ux0/data/blackops; mkdir -p $E/gfx; mkdir -p $E/gfx/mpguns; rsync -a build/mpguns/ $E/gfx/mpguns/; for f in $M.pak $M.env $M.fx mp.looks; do [ ! -f build/$f ] || cmp -s build/$f $E/gfx/$f || cp -c build/$f $E/gfx/$f; done
export KEEPMATCH=1 ARGS="+set logfile 0 +set dedicated 1 +set bo1_headless 1 +set systemlink 0 +set net_port 28960 +set demo_enabled 0 +set onlinegame 1 +set bo1_offline_menus 1 +set bo1_mod_svprof 1 +set sv_botsAllowMovement 1 +set sv_botsPressAttackBtn 1 +set sv_botsPressMeleeBtn 1 +set sv_maxclients 12 +set bo1_testclient 1 +set vita_match 1 $* +map $M"; exec tools/front.sh $N $T
