#!/bin/sh
# builder/build.sh: the data builder's programs -> builder/build/bin. On a Mac (ffmpeg, lz4 from Homebrew), or on Windows in MSYS2's CLANG64 window: the same compiler and library as on the Mac, so what order things are worked out in is the same.
# On Windows FF names the folder of builder/ffmpeg.sh, whose ffmpeg has only what is needed here.
set -e; cd "$(dirname "$0")/.."; B=builder/build; O=$B/obj; mkdir -p $O $B/bin; F="-std=c++17 -O2 -w -ffp-contract=off"
case $(uname -s) in
Darwin) H=/opt/homebrew; F="$F -I$H/include"; X=; R=; Z=-lz; L=$H/lib/liblz4.a; A="-L$H/lib -lavcodec -lavutil -lswresample";;
*) X=.exe; F="$F -D_FILE_OFFSET_BITS=64 -D__USE_MINGW_ANSI_STDIO=1"; Z="-static -lz"; L="-static -llz4"; FF=${FF:-$B/ffmpeg}; F="$F -I$FF/include"; A="-static -L$FF/lib -lavcodec -lswresample -lavutil -lx264 -lbcrypt -lole32 -luser32 -lz"
 printf '<?xml version="1.0" encoding="UTF-8" standalone="yes"?><assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0"><application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><activeCodePage xmlns="http://schemas.microsoft.com/SMI/2019/WindowsSettings">UTF-8</activeCodePage></windowsSettings></application></assembly>' > $O/utf8.xml; echo '1 24 "utf8.xml"' > $O/utf8.rc; (cd $O && windres utf8.rc -O coff -o utf8.o); R=$O/utf8.o;; # folders with any letters in their names
esac
sh bake/wavelet.sh $O $F
c() { t=$1; s=$2; shift 2; clang++ $F -o $B/bin/$t$X $s $R "$@" || { echo "FAILED $t"; exit 1; }; }
P=; for j in "account tools/zone/account.cpp $Z" "bake bake/bake.cpp $O/wavelet.o $Z" "env bake/env.cpp $O/wavelet.o $Z" "room bake/room.cpp $O/wavelet.o $Z" "films bake/films.cpp $O/wavelet.o $Z" "sounds bake/sound.cpp $A $Z"; do c $j & P="$P $!"; done
clang -O2 -w ${F#*-w} -o $B/bin/pack$X tools/pack.c $R $L $Z || exit 1; for p in $P; do wait $p; done
[ -z "$X" ] || cp $FF/bin/ffmpeg.exe $B/bin/; strip $B/bin/* 2>/dev/null || true; ls -la $B/bin
