#!/bin/sh
# tools/kino.sh [seconds] [more engine arguments]: Kino der Toten on the emulator, no picture, one test player.
T=${1:-60}; shift; exec "$(dirname "$0")/emu.sh" "+set logfile 0 +set dedicated 1 +set bo1_zombies 1 +set bo1_headless 1 +set systemlink 1 +set net_port 28960 +set sv_maxclients 4 +set bo1_expected_players 1 +set bo1_lobby_chars \"0 1 2 3\" +set bo1_testclient 1 +set bo1_testclient_fight 1 +set bo1_testclient_god 1 +set bo1_mod_svprof 1 $* +map ${MAP:-zombie_theater}" "$T"
