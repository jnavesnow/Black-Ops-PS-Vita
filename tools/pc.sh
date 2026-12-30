#!/bin/sh
# build/pc.sh <address in the emulator>...: where in the program that is
for a in "$@"; do ~/vitasdk/bin/arm-vita-eabi-addr2line -f -C -i -e ${ELF:-build/blackops.elf} $(printf 0x%x $((a-0x1000))) | paste - - | sed "s|$PWD/||"; done
