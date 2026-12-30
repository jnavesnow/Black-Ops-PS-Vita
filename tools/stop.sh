#!/bin/sh
# tools/stop.sh: ends the emulators and scripts of this project's tests, and only those (they run with build/emu*.yml)
pkill -f "tools/ne[t].sh"; pkill -f "tools/play-em[u]"; pkill -f "tools/p[p].sh"; pkill -9 -f "blackops-vita/build/em[u][-0-9a-z]*.yml"; pkill -f "net/standi[n].py"; exit 0
