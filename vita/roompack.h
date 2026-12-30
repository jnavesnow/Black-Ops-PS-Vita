// A room as one unmoving eye sees it, drawn on the Mac (bake/room.cpp), for vita/gfxroom.h: build/<map>.room. Six pictures round about the eye and the surfaces the eye can see, for the depth alone.
#pragma once
#include <stdint.h>
enum { GR_MAGIC = 0x524F4F4D, GR_VERSION = 1, GR_FACES = 6 };
struct GrFace { float side[3][3]; uint16_t size, levels, half, halfLevels; uint32_t light, colour; }; // side: right, up, forward; light: strength (UBC4), colour: at full strength (UBC1); both offsets in the video part
struct GrGroup { float lo[3], hi[3]; uint32_t index, base; uint32_t count, face; };                     // index: first, in uint16; base: byte offset of its points (float[3]), both in the video part
struct GrThing { float m[3][4]; };                                                                       // what stands there: while one of them is not at its place, the room is drawn as any other
struct GrHead { uint32_t magic, version; float eye[3], k; uint32_t groups, things, at, bytes; GrFace face[GR_FACES]; }; // k: a face's half in its picture (a little less than 0.5: a rim for the filter); behind the head: GrGroup[], GrThing[]; at, bytes: the video part in the file
