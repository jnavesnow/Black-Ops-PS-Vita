#!/bin/sh
# tools/pad.sh DIR "6:40 8:40 9.5:4000 ...": writes fakepad.txt for an emulator: second:buttons(hex) each for 0.3 s; second-second:buttons holds; l/r sticks: second-second:buttons:lx:ly:rx:ry
cd "$(dirname "$0")/.."; F=build/$1/ux0/data/blackops/fakepad.txt; mkdir -p "$(dirname $F)"; rm -f "$(dirname $F)/fakeuse.txt"; : > $F
for i in $2; do echo $i | awk -F: '{ n=split($1,t,"-"); a=t[1]; b=(n>1)?t[2]:a+0.3; print a, b, ($3==""?128:$3), ($4==""?128:$4), ($5==""?128:$5), ($6==""?128:$6), $2 }' >> $F; done
