#!/bin/sh
# bake/wavelet.sh: the engine's own reader of wavelet pictures (12 in the whole game: the title's logo, light beams) as an object for the tools: build/wavelet.o, or in the folder that is named, with the compiler's switches behind it
cd "$(dirname "$0")/.."; O=${1:-build}; [ $# = 0 ] || shift; { echo '#include <cstdlib>
#define __cdecl
#define iassert(x)
#define __debugbreak()
static inline bool Assert_MyHandler(...) { return true; }'; grep -v '^#' engine/src/gfx_d3d/r_image_wavelet.h; grep -v '^#include' engine/src/gfx_d3d/r_image_wavelet.cpp; cat bake/wavelet.inc; } > $O/wavelet.cpp; clang++ ${@:--std=c++17 -O2 -w} -fms-extensions -Wno-c++11-narrowing -c -o $O/wavelet.o $O/wavelet.cpp
