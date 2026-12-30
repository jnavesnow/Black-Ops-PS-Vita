#!/bin/sh
# tools/try.sh "<more engine arguments>" [pictures] [seconds between]: a short look: loads the map, takes a few pictures, ends at once. DIR=emu2 for a second one at the same time. The sheet goes to build/$DIR-sheet.png.
cd "$(dirname "$0")/.."; export DIR=${DIR:-emu-play}; N=${2:-3}; I=${3:-3}; LINES_=0 FROM=${FROM:-2} tools/play.sh $((N*I+${FROM:-2}-1)) $I "$1" > build/$DIR-try.txt 2>&1; OUT=$DIR tools/look.sh 2 900 build/$DIR-[01]*.png; grep -a -i "fault\|ended by itself" build/$DIR-try.txt | head -5
