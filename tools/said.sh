#!/bin/sh
# tools/said.sh [lines] ["more|patterns"]: what both emulators of tools/lobby.sh have said about the lobby and joining
cd "$(dirname "$0")/.."; for D in emu-play emu2; do echo "== $D"; E=build/$D/ux0/data/blackops; ls $E | grep "run-\|lobby\|next" | tr '\n' ' '; cat $E/run-*.txt $E/log.txt 2>/dev/null | grep -a "VITA lobby\|VITA menu: [0-9.]* s: [0-9] open\|refused\|script error\|VITA join\|VITA host\|VITA stop${2:+\|$2}" | cut -c1-${WIDE:-170} | tail -${1:-24}; grep -a "fault\]" build/$D.log | head -2; done; uptime | sed 's/.*load/load/'
