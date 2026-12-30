#!/bin/sh
# builder/ffmpeg.sh: an ffmpeg with only what the data builder needs (reads Bink and WMA, writes H.264 and AAC), for Windows in MSYS2's CLANG64 -> builder/build/ffmpeg. With x264 it is under the GPL.
set -e; cd "$(dirname "$0")"; mkdir -p build; cd build; V=9.1; SUM=1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433
[ -f ffmpeg.tar.xz ] || curl -fsSL -o ffmpeg.tar.xz https://ffmpeg.org/releases/ffmpeg-$V.tar.xz; echo "$SUM  ffmpeg.tar.xz" | sha256sum -c -; [ -d ffmpeg-$V ] || tar xf ffmpeg.tar.xz; P=$PWD/ffmpeg; cd ffmpeg-$V
./configure --prefix="$P" --cc=clang --cxx=clang++ --disable-everything --disable-autodetect --disable-network --disable-doc --disable-debug --disable-ffplay --disable-ffprobe --disable-shared --enable-static --pkg-config-flags=--static --extra-ldflags=-static \
 --enable-gpl --enable-libx264 --enable-protocol=file,pipe --enable-demuxer=bink,rawvideo --enable-decoder=bink,binkaudio_dct,binkaudio_rdft,wmav2,rawvideo,pcm_s16le,wrapped_avframe --enable-encoder=libx264,aac --enable-parser=h264,aac --enable-muxer=mp4 \
 --enable-indev=lavfi --enable-filter=scale,setsar,format,null,anull,amix,alimiter,pan,aresample,aformat,testsrc,sine
make -j"$(nproc)" > ../ffmpeg.log 2>&1 || { tail -40 ../ffmpeg.log; exit 1; }; make install > /dev/null; cp COPYING.GPLv2 "$P/ffmpeg-license.txt"; ls -la "$P/bin"
