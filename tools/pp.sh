#!/bin/sh
# tools/pp.sh DIR "pad plan" seconds from interval [arguments]: a map with scripted presses, pictures to build/DIR-NN.png, the menu's lines of the log to build/DIR-menu.txt
cd "$(dirname "$0")/.."; D=$1; P=$2; T=$3; F=$4; I=$5; shift 5; mkdir -p build/$D/ux0/data/blackops; tools/pad.sh $D "$P"; cp tools/play.sh tools/play-$D.sh; FROM=$F LINES_=1 DIR=$D tools/play-$D.sh $T $I "$@" > build/$D-run.txt 2>&1; rm -f tools/play-$D.sh build/$D/ux0/data/blackops/fakepad.txt
OUT=$D tools/look.sh ${COLS:-4} ${WIDE:-600} build/$D-[0-9][0-9].png; grep -a "VITA menu\|VITA settings\|VITA stop\|VITA no \|VITA script error" build/$D/ux0/data/blackops/log.txt | cut -c1-200 > build/$D-menu.txt; grep -a "fault\]" build/$D.log | head -3
