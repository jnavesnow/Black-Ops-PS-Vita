// bake/zone.h: the PC game's zones, read on the Mac. build/kbz/<zone>.kbz is a zone as tools/zone (build/account zone.ff out.kbz) lays it out for a
// 64-bit machine: blocks, then where the pointers are. The structs are the engine's own (engine/src/gfx_d3d, xanim) at that size.
#pragma once
#include "port.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <algorithm>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int16_t s16; typedef int32_t s32;
struct LoadDef { u8 levels, flags; u16 pad; s32 format, size; u8 data[1]; };
struct Image { LoadDef *load; u8 mapType, semantic, category, delay, picmip[2], noPicmip, track; s32 card[2]; u16 w, h, d; u8 levels, streaming; u32 base; void *pixels; u32 loaded; u8 skipped; const char *name; u32 hash; };
struct TexDef { u32 hash; char first, last; u8 sampler, semantic; u8 mature, pad[7]; Image *image; };
struct Const { u32 hash; char name[12]; float v[4]; };
struct Technique { const char *name; u16 flags, passes; };
struct Techset { const char *name; u8 vertFormat, unused; u16 flags; Technique *tech[130]; };
struct Material { const char *name; u32 gameFlags; u8 pad, sortKey, rows, cols; u8 tail[24]; u8 entry[130]; u8 nTex, nConst, nState, stateFlags, region, mips; Techset *techset; TexDef *tex; Const *consts; u32 (*state)[2]; };
struct Tris { float lo[3]; s32 layerData; float hi[3]; s32 firstVertex; u16 verts, tris; s32 baseIndex; float himip; s32 stream2; };
struct Surface { Tris t; Material *mat; u8 lightmap, probe, light, flags; float bounds[2][3]; };
struct WVert { float p[3], sign; u8 c[4]; float uv[2], lm[2]; u8 n[4], t[4]; };
struct Lightmaps { Image *primary, *secondary, *secondaryB; };
struct BrushModel { float w[7], bounds[2][3]; u32 count, start; };
struct RigidList { u16 bone, verts, tri, tris; void *tree; };
struct PVert { float p[3], sign; u8 c[4]; u16 uv[2]; u8 n[4], t[4]; };
struct XSurface { u8 tile, lists; u16 flags, verts, tris, baseTri, baseVert; u16 *idx; s16 blend[4]; u16 *vertsBlend; float *tension; PVert *v; void *vb; RigidList *list; void *ib; s32 parts[5]; };
struct Lod { float dist; u16 n, first; s32 parts[5]; u8 lod, smc, smcBits, unused; };
struct XModel { const char *name; u8 bones, roots, surfs, ramp; u16 *boneNames; u8 *parents; s16 *quats; float *trans; u8 *partClass; float *baseMat; XSurface *surf; Material **mat; Lod lod[4]; u8 autoDist; void *coll; s32 nColl, contents; void *boneInfo; float radius, lo[3], hi[3]; s16 lods, collLod; };
struct SModel { float cull, o[3], axis[3][3], scale; XModel *model; s32 flags; u16 cache[4], handle; u8 probe, light; };
struct Tree { float lo[3], hi[3]; u16 children, surfs, firstSurf, models; u16 *model; s32 childOffset; };
struct Cell; struct Portal { u8 w[4]; void *hull, *q; float plane[4]; u8 side[4], pad[4]; Cell *cell; float (*v)[3]; u8 nv; float axis[2][3]; };
struct Cell { float lo[3], hi[3]; s32 trees; Tree *tree; s32 portals; Portal *portal; s32 groups; s32 *group; u8 probes; u8 *probe; };
static_assert(sizeof(Image)==72&&sizeof(TexDef)==24&&sizeof(Material)==208&&sizeof(Techset)==1056&&sizeof(Surface)==88&&sizeof(WVert)==44&&sizeof(PVert)==32&&sizeof(XSurface)==104&&sizeof(RigidList)==16&&sizeof(SModel)==80&&sizeof(Tree)==48&&sizeof(Cell)==88&&sizeof(Portal)==96&&sizeof(BrushModel)==60,"layout");
static_assert(offsetof(XModel,surf)==64&&offsetof(XModel,lod)==80&&offsetof(XModel,coll)==216&&offsetof(XModel,radius)==240,"XModel");
enum { A_XMODEL = 5, A_MATERIAL = 6, A_TECHSET = 7, A_IMAGE = 8, A_COMWORLD = 13, A_GFXWORLD = 17, A_LIGHTDEF = 18, A_FX = 28 };
#include "../tools/zone/layout_gen.h"
struct Asset { u32 type; u8 *p; };
struct Zone { std::vector<u8> file; std::vector<u8*> block; std::vector<Asset> assets; };
static std::vector<u8> readAll(const std::string &p) { FILE *f = fopen(p.c_str(), "rb"); if (!f) { fprintf(stderr, "no %s\n", p.c_str()); exit(1); } fseek(f, 0, SEEK_END); std::vector<u8> b(ftell(f)); rewind(f); if (fread(b.data(), 1, b.size(), f) != b.size()) exit(1); fclose(f); return b; }
static Zone *zoneRead(const std::string &path) {
    Zone *z = new Zone; z->file = readAll(path); const u8 *p = z->file.data(); if (memcmp(p, "KBZ1", 4)) { fprintf(stderr, "%s: not a kbz\n", path.c_str()); exit(1); }
    u32 nb; memcpy(&nb, p + 8, 4); const u32 *size = (const u32 *)(p + 12); const u8 *c = p + 12 + 4 * nb; u32 nr, na; memcpy(&nr, c, 4); memcpy(&na, c + 4, 4); c += 8;
    for (u32 i = 0; i < nb; ++i) { u8 *b = size[i] ? (u8 *)calloc(1, size[i] + 16) : nullptr; if (size[i] && i != 1) { memcpy(b, c, size[i]); c += size[i]; } z->block.push_back(b); }
    for (u32 i = 0; i < nr; ++i) { u8 sb = c[0], tb = c[5]; u32 so, to; memcpy(&so, c + 1, 4); memcpy(&to, c + 6, 4); c += 10; void *t = z->block[tb] + to; memcpy(z->block[sb] + so, &t, 8); }
    for (u32 i = 0; i < na; ++i) { Asset a; memcpy(&a.type, c, 4); u32 o; memcpy(&o, c + 5, 4); a.p = z->block[c[4]] + o; c += 9; z->assets.push_back(a); } return z;
}
struct Zones { // several zones; what one only names (",name") is taken from the zone that holds it
    std::vector<Zone *> z; std::map<std::pair<u32, std::string>, u8 *> by;
    static const char *nameOf(u32 type, u8 *p) { return type == A_IMAGE ? ((Image *)p)->name : *(const char **)p; }
    void add(const std::string &path) { Zone *n = zoneRead(path); z.push_back(n); for (auto &a : n->assets) if (a.type == A_XMODEL || a.type == A_MATERIAL || a.type == A_TECHSET || a.type == A_IMAGE || a.type == A_GFXWORLD || a.type == A_LIGHTDEF || a.type == A_COMWORLD || a.type == A_FX || a.type == 0x25 /* tables */) { const char *s = nameOf(a.type, a.p); if (s && *s != ',') by.emplace(std::make_pair(a.type, std::string(s)), a.p); } }
    template <class T> T *real(u32 type, T *p) { if (!p) return p; const char *s = nameOf(type, (u8 *)p); if (!s || *s != ',') return p; auto i = by.find({ type, s + 1 }); return i == by.end() ? p : (T *)i->second; }
    template <class T> T *find(u32 type, const char *s) { auto i = by.find({ type, s }); return i == by.end() ? nullptr : (T *)i->second; }
    u8 *world() { for (auto &i : by) if (i.first.first == A_GFXWORLD) return i.second; return nullptr; }
};
static inline float half(u16 h) { if (!h) return 0; u32 b = (u32)(h & 0x8000) << 16 | (((h & 0x7fff) << 13) + (112u << 23)); float f; memcpy(&f, &b, 4); return f; }
static inline void unitVec(const u8 *b, float *o) { float s = b[3] * 0.0039215689f + 0.75294119f; for (int k = 0; k < 3; ++k) o[k] = (b[k] * 0.0078740157f - 1.0f) * s; }
#define W_(w, T, f) (*(T *)((w) + L_GfxWorld__##f))
