#!/bin/sh
# tools/files.sh <folder>: puts the game files the test reads (no more) into <folder>/game: 57 of the install's zones, packed again so that a Vita unpacks them fast (tools/pack.c; kept in build/zones), and one small pack.
# zombie_pentagon_patch.ff is of October 2011 and calls functions this install's patch.ff (November 2010) lacks: Five runs without it.
G="$HOME/Documents/Call of Duty - Black Ops"; cd "$(dirname "$0")/.."; case $1 in /*) D=$1/game;; *) D=$OLDPWD/$1/game;; esac; mkdir -p "$D/zone/Common" "$D/zone/English" "$D/main"
[ build/pack -nt tools/pack.c ] || clang -O2 -I/opt/homebrew/include tools/pack.c /opt/homebrew/lib/liblz4.a -lz -o build/pack || exit 1
MP="mp_array mp_cairo mp_cosmodrome mp_cracked mp_crisis mp_duga mp_firingrange mp_hanoi mp_havoc mp_mountain mp_nuked mp_radiation mp_russianbase mp_villa"   # the 14 maps of the multiplayer game
mkdir -p build/zones; { for z in code_pre_gfx_mp code_post_gfx_mp code_post_gfx patch_mp patch common_zombie zombie_theater zombie_theater_patch zombie_pentagon frontend terminal zombietron zombietron_patch common_mp ui_mp $MP; do echo Common/$z; done
for z in code_pre_gfx_mp code_post_gfx_mp code_post_gfx dev_mp patch_mp patch common_zombie zombie_theater zombie_pentagon frontend terminal zombietron common_mp ui_mp $MP; do echo English/en_$z; done; } > build/zones/list
while read z; do n=build/zones/${z#*/}.ff; [ $n -nt build/pack ] || echo "$G/zone/$z.ff" $n; done < build/zones/list | tr '\n' '\0' | xargs -0 -P 4 -I{} sh -c 'l="{}"; o="${l##* }"; build/pack "${l% *}" "$o.new" && mv "$o.new" "$o"'
while read z; do cp -c build/zones/${z#*/}.ff "$D/zone/$z.ff" || exit 1; done < build/zones/list
cp -c "$G/localization.txt" "$D/"; du -sh "$D"
cp -c "$G/main/iw_00.iwd" "$D/main/"   # the engine's own settings, 3 MB
python3 - "$G/main/localized_English_iw00.iwd" "$D/main/localized_English_iw00.iwd" <<'P'
import sys,zipfile   # the engine only wants to see that there is a language; the sounds in it are for later
a=zipfile.ZipFile(sys.argv[1]); n=min(a.infolist(),key=lambda i:i.file_size if i.file_size else 1<<30); zipfile.ZipFile(sys.argv[2],'w',zipfile.ZIP_DEFLATED).writestr(n.filename,a.read(n)); print('language stand-in:',n.filename,n.file_size,'bytes')
P
