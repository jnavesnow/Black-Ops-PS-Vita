// The picture of a map as bake/bake.cpp packs it on the Mac and vita/gfx.cpp loads it. One file: head, sections (offset, bytes, count), data.
#pragma once
#include <stdint.h>
enum { GP_MAGIC = 0x47504f42, GP_VERSION = 7 };
enum GpSection { GP_TEX, GP_TEXDATA, GP_PROG, GP_MAT, GP_WVERT, GP_WINDEX, GP_CLUSTER, GP_MASK, GP_BRUSH, GP_SHAPE, GP_PART, GP_SVERT, GP_SINDEX, GP_INST, GP_CELL, GP_PORTAL, GP_PVERT, GP_NODE, GP_PLANE, GP_LIGHT, GP_EXPO, GP_EXPOPLANE, GP_LOOK, GP_SKY, GP_NAMES, GP_SKIN, GP_BASE, GP_WEIGHT, GP_GRIDROW, GP_GRIDRAW, GP_GRIDPOINT, GP_GRIDCUBE, GP_LAMP, GP_BUNCH, GP_SECTIONS };
struct GpHead { uint32_t magic, version, bytes, pad; char map[32]; float lo[3], hi[3]; float fog[12]; float fogDog[12]; float exposure, lightScale; uint16_t gridLo[3], gridHi[3]; uint8_t gridRow, gridCol, gridSun, gridPad; struct { uint32_t at, bytes, count; } s[GP_SECTIONS]; };
// fog: start, half distance, half height, base height, r, g, b, scale, opacity
struct GpTex { uint32_t at, bytes; uint16_t w, h; uint8_t levels, fmt, clamp, kind; uint32_t name; };          // at: in GP_TEXDATA; fmt: 0 UBC1, 1 UBC3, 2 565, 3 UBC4, 4 RGBA8
struct GpProg { char v[12], f[20]; };
enum { GP_OPAQUE, GP_CUTOUT, GP_BLEND, GP_ADD, GP_MUL, GP_MUL2, GP_PREMUL, GP_SCREEN, GP_GLOW, GP_HOLE, GP_BLENDS }; // GP_HOLE: nothing to see; where what one sees lies inside of this body, no water is drawn (mc_water_cutaway: the inside of a boat)
  // GP_GLOW: colour x alpha + what is there, the display only (the shaders of the other GP_ADD ones do that themselves)
// // GP_SCREEN: colour x (1 - what is there) + what is there, effects only
struct GpMat { uint16_t tex[4]; uint8_t prog, blend, cull, zwrite, offset, layers, lightmap, light, sort, gloss, edge, pad; float uv; uint32_t name; }; // sort: 0 opaque, 1 cut out, 2 sky, 10 + the PC's sort key for what is laid over // light: GP_LIGHT + 1, 0 = none that changes
struct GpWVert { float p[3]; int16_t uv[2]; uint16_t lm[2]; uint8_t c[4]; };                                      // + int16_t uv[2] per further layer
struct GpCluster { float lo[3], hi[3]; uint32_t index, base; uint16_t count, mat, mask, pad; };                    // index: first, in uint16; base: byte offset in GP_WVERT
struct GpMask { uint64_t b[2]; };                                                                                   // cells
struct GpBrush { uint32_t first, count; float lo[3], hi[3]; };                                                      // clusters of brush model i
struct GpBunch { uint16_t brush, count, member[10]; float org[10][3]; };                                               // moving walls that mostly hang still together (the boards of a window): brush draws them all in one, as long as each member is at its org; packs without the section are fine
struct GpShape { float scale, org[3], radius; float dist[4]; uint16_t part[4], parts[4]; uint32_t name; uint32_t skin, base; uint16_t bones, moves; }; // moves: may be drawn away from its place (zombies, doors, weapons); bones > 1: GP_SKIN from skin on, one per part, GP_BASE from base on, one per bone
struct GpSkin { uint32_t weights; int32_t bits[5]; };                                                                   // weights: byte offset in GP_WEIGHT, 4 bones and 4 weights a point; bits: the bones the part hangs on
struct GpBase { float q[4], t[3], w; };
struct GpGridPoint { uint16_t cube; uint8_t light, trace; }; // cube: GP_GRIDCUBE, 6 sides of 4 bytes, square roots like GpInst.cube
struct GpPart { uint32_t index, base; uint16_t count, mat; };
struct GpSVert { int16_t p[4]; int16_t uv[2]; int8_t n[4]; uint8_t c[4]; };
struct GpInst { float m[3][4]; uint8_t cube[6][4]; float lo[3], hi[3], cull; uint16_t shape, mask; uint8_t light, pad[3]; float ldir[3], lpow; }; // cube: +x -x +y -y +z -z
struct GpCell { float lo[3], hi[3]; uint16_t portal, portals; };
struct GpPortal { float plane[4]; uint16_t vert, verts, to, pad; };
struct GpLight { uint16_t number, pad; float col[3], col2[3]; float org[3], radius; char event[8]; };
struct GpExpo { uint16_t plane, planes; float exposure; };
struct GpLook { char name[40]; float curve[8]; uint8_t lut[16][16][16][4]; float bloom[40]; };                      // [b][g][r]
// gloss, edge: guns that shine (program "mre", tex[1] = root of the metal's colour x strength, roughness in alpha): gloss / 255 is what that picture is multiplied with, edge / 16 how much more shines at the edges
struct GpSky { uint16_t tex[6]; float scale; };
// build/<map>.env (bake/env.cpp): the PC's reflection cubes, as they are from 64 x 64 on, RGBA8 with all smaller levels, each side beginning on a 2 KB border.
enum { GE_MAGIC = 0x564E4542, GE_VERSION = 1 };
struct GeHead { uint32_t magic, version, probes, rooms, size, levels, bytes, at; }; // bytes: of one cube; at: where the first begins; behind the head: GeProbe[probes], float[rooms][6][4]
struct GeProbe { float org[3]; uint32_t room, rooms; };
// build/<map>.fx (bake/fx.inc): the effects' materials and pictures: a head like a map's with GP_TEX, GP_TEXDATA, GP_NAMES, and in GP_MAT these, sorted by name:
struct FxRoof { float scale[3], add[3]; uint8_t z[256][256]; }; // in GP_MASK of an effects file: the PC's map of roofs (GfxWorld outdoorImage), half as fine: place x scale + add, 0..1; [y][x]
enum { GF_FOG = 1, GF_FADE = 2, GF_ADD = 4, GF_DOT = 8, GF_CLOUD = 16, GF_OUT = 32, GF_MARK = 64, GF_WARP = 128 }; // towards the fog's colour; the fog takes from the strength; colour x strength; strength x its own brightness; a cloud of particles; only under the open sky; lies on a wall; shifts the picture behind it (gfxwarp.h): the picture is a normal map, fall how far in units
struct GfMat { uint32_t name; uint16_t tex; uint8_t flags, blend, cull, depth, sort, offset; float feather, eye, fall[2], begin[3], end[3]; }; // feather: how fast it goes near the eye (0: not); eye: units nearer to the eye; fall: angle^2 x [0] + [1] is how much of begin, the rest end; depth: 0 shows through everything
