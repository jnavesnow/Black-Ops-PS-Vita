#!/bin/sh
# bake/art.sh: the bubble's icon, the start screen (LiveArea) and the picture while the program starts, from the owner's own copy of the game -> build/sce_sys, which tools/build.py packs. All of it is the game's artwork: never publish it.
# icon0: the skull of blopszm.ico; bg: the title screen's picture; startup (the button on it): the logo of cod.bmp; pic0: the title screen as the game puts it together. The Vita takes pictures with a palette only.
cd "$(dirname "$0")/.."; G="${GAME:-$HOME/Documents/Call of Duty - Black Ops}"; A=build/art; O=build/sce_sys; mkdir -p $A $O/livearea/contents
[ build/art-out -nt bake/art.cpp ] || clang++ -std=c++17 -O2 -w -o build/art-out bake/art.cpp build/wavelet.o -lz || exit 1
build/art-out $A menu_background_press_start logo_cod5 | while read n w h; do ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s ${w}x$h -i $A/$n.raw $A/$n.png < /dev/null; rm $A/$n.raw; done
P="split[a][b];[a]palettegen=max_colors=256:reserve_transparent=0[p];[b][p]paletteuse=dither=sierra2_4a"; T=$A/menu_background_press_start.png; L=$A/logo_cod5.png
ffmpeg -v error -y -i "$G/blopszm.ico" -map 0:v:0 -vf "scale=128:128:flags=area,format=rgb24,$P" -pix_fmt pal8 $O/icon0.png
ffmpeg -v error -y -i $T -vf "scale=889:500:flags=area,crop=840:500,format=rgb24,$P" -pix_fmt pal8 $O/livearea/contents/bg.png
ffmpeg -v error -y -i "$G/cod.bmp" -vf "scale=280:112:flags=area,pad=280:158:0:23:black,format=rgb24,$P" -pix_fmt pal8 $O/livearea/contents/startup.png
ffmpeg -v error -y -i $T -i $L -filter_complex "[0]scale=960:544:flags=area,format=rgb24[t];[1]scale=400:100[l];[t][l]overlay=280:222,format=rgb24,$P" -pix_fmt pal8 -frames:v 1 $O/pic0.png
printf '<?xml version="1.0" encoding="utf-8"?>\n<livearea style="a1" format-ver="01.00" content-rev="1">\n  <livearea-background><image>bg.png</image></livearea-background>\n  <gate><startup-image>startup.png</startup-image></gate>\n</livearea>\n' > $O/livearea/contents/template.xml
python3 - <<'Y' # only what the Vita knows: no pHYs
import glob,struct
for f in glob.glob('build/sce_sys/**/*.png',recursive=True):
    b=open(f,'rb').read(); p=8; o=b[:8]
    while p<len(b): n,=struct.unpack('>I',b[p:p+4]); o+=b'' if b[p+4:p+8]==b'pHYs' else b[p:p+12+n]; p+=12+n
    open(f,'wb').write(o)
Y
