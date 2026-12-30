#!/bin/sh
# tools/starts.sh <folder> <seconds> [vpk]: starts Five from the menu again and again until the map's file is loaded; keeps both logs of each start that ends before that in build/hang.
cd "$(dirname "$0")/.."; t0=$(date +%s); n=0; bad=0; S="${SEEN:-Loaded fastfile 'zombie_pentagon'}"
while [ $(($(date +%s)-t0)) -lt $2 ]; do n=$((n+1)); DIR=$1 FAKE=${MENU:-3} VPK=${3:-build/blackops.vpk} LINES_=1 UNTIL="$S" tools/emu.sh "" 25 > build/hang/$1.txt
grep -a -q "$S" build/$1/ux0/data/blackops/log.txt || { bad=$((bad+1)); cp build/$1/ux0/data/blackops/log.txt build/hang/$1-$n-log.txt; cp build/$1.log build/hang/$1-$n-emu.txt; cp build/$1/ux0/data/blackops/err.txt build/hang/$1-$n-err.txt; grep "ended by itself" build/hang/$1.txt; }; done; echo "$1 ${3:-new}: $n starts, $bad bad"
