// Part of gfx.cpp: draws the game's effects: flashes, smoke, blood, sparks (build/<map>.fx for the pictures, fx.cpp for what is there).
#include "fxdraw.h"
static void markOpen(void); // gfxmark.h
static unsigned freeVideo(void);
enum { FX_RINGS = BUFFERS + 1 }; static int s_fxUsed[FX_RINGS]; // which picture last took them: the chip may read that long
struct FxMat { Mat m; GfMat g; mutable const VProg *sv; mutable const FProg *sf; mutable bool asked; }; static bool s_softNow; static float s_vpWas[16]; static SceGxmTexture s_softT; /* gfxwarp.h */ static FxMat *s_fxMat; static int s_fxMats; static const char *s_fxName; static Block s_fxArt[8], s_fxRing[FX_RINGS], s_fxBox; static const uint16_t *s_fxBoxI; static FxFrame *s_fx; static bool s_fxNow; static uint8_t *s_fxMade; static const FxRoof *s_fxRoof; // s_fxMade: memory the processor can read and write fast; the chip's own it cannot
enum { FX_RING = FX_VERTS * 32 + FX_INDICES * 2, FX_BOX = 2048 }; struct FxBox { int16_t p[3]; int8_t a[2]; };
int gfxFxMat(const char *n) { int a = 0, b = s_fxMats - 1; while (a <= b) { const int m = (a + b) / 2, d = strcmp(n, s_fxName + s_fxMat[m].g.name); if (!d) return m; if (d < 0) b = m - 1; else a = m + 1; } return -1; }
enum { FX_PARTS = 96 << 10 }; static uint16_t s_fxIn[FX_BOX], s_fxCell[2][65]; static Block s_fxPart; static unsigned s_fxPartOf; static int s_fxParts; // which flakes are in each of a cloud's 64 parts; the corners of this picture's
static float die(void) { return rand() / (float)RAND_MAX; }
static void bell(float *a, float *b) { float x, y, s; do { x = die() * 2 - 1; y = die() * 2 - 1; s = x * x + y * y; } while (s >= 1 || s == 0); s = sqrtf(-2 * logf(s) / s); *a = x * s; *b = y * s; }
static void fxBoxes(void) // R_CreateParticleCloudBuffer: 1024 places evenly in a box, 1024 more towards its middle; mixed, so that any first n are all over
{
    FxBox *v = (FxBox *)s_fxBox.p; uint16_t *o = (uint16_t *)(v + FX_BOX * 4); s_fxBoxI = o; int lfsr = 511, at = 0;
    for (int x = 0; x < 8; ++x) for (int y = 0; y < 8; ++y) for (int z = 0; z < 16; ++z)
    {
        float p[2][3] = { { (die() + x) * 0.25f - 1, (die() + y) * 0.25f - 1, (die() + z) * 0.125f - 1 } }, r[4]; bell(r, r + 1); bell(r + 2, r + 3); for (int k = 0; k < 3; ++k) p[1][k] = fmaxf(-1, fminf(1, r[k] * 0.25f));
        for (int g = 0; g < 2; ++g) for (int c = 0; c < 4; ++c) { FxBox &b = v[(at + g * 1024) * 4 + c]; for (int k = 0; k < 3; ++k) b.p[k] = (int16_t)(p[g][k] * 32767); b.a[0] = c & 2 ? 127 : -127; b.a[1] = c & 1 ? 127 : -127; }
        lfsr = (-(lfsr & 1) & 0x240) ^ (lfsr >> 1); at = lfsr & 0x3FF;
    }
    for (int i = 0; i < FX_BOX; ++i) for (int k : { 0, 1, 2, 2, 1, 3 }) *o++ = i * 4 + k;
    uint16_t *l = s_fxIn; for (int g = 0; g < 2; ++g) for (int c = 0; c < 64; ++c) { s_fxCell[g][c] = l - s_fxIn; for (int i = 0; i < 1024; ++i) { const int16_t *p = v[(g * 1024 + i) * 4].p; int w = 0; for (int k = 0; k < 3; ++k) w = w * 4 + ((p[k] + 32768) >> 14); if (w == c) *l++ = i; } s_fxCell[g][c + 1] = l - s_fxIn; }
}
// A cloud is around the player and much larger than what one sees of it (WMD's snow: 50 clouds, 100,000 triangles): it goes to the chip in 64 parts, and only those that may be in the picture. The same flakes, in the same places.
static bool fxParts(const FxCloud &c)
{
    if (!s_fxPart.p) return false; if (s_fxPartOf != s_frame) s_fxPartOf = s_frame, s_fxParts = 0; const int g = c.gauss, last = c.first + c.count; uint16_t *const to = (uint16_t *)s_fxPart.p + FX_PARTS * (s_frame % BUFFERS) + s_fxParts, *o = to, *const end = to + (FX_PARTS - s_fxParts);
    float pl[5][4], wide[5], size = 0; for (int a = 0; a < 2; ++a) size += sqrtf(c.axis[a][0] * c.axis[a][0] + c.axis[a][1] * c.axis[a][1]) / 2;
    for (int i = 0; i < 5; ++i) { float w[4]; for (int k = 0; k < 4; ++k) w[k] = s_vp[12 + k] + (i == 4 ? 0 : (i & 1 ? -1 : 1) * s_vp[(i >> 1) * 4 + k]); for (int k = 0; k < 4; ++k) pl[i][k] = w[0] * c.m[0][k] + w[1] * c.m[1][k] + w[2] * c.m[2][k] + (k == 3 ? w[3] : 0); wide[i] = 0.25f * (fabsf(pl[i][0]) + fabsf(pl[i][1]) + fabsf(pl[i][2])) + size * sqrtf(dot3(w, w)); }
    for (int k = 0; k < 64; ++k)
    {
        const float x = (k >> 4) * 0.5f - 0.75f, y = (k >> 2 & 3) * 0.5f - 0.75f, z = (k & 3) * 0.5f - 0.75f; bool out = false; for (int i = 0; i < 5 && !out; ++i) out = pl[i][0] * x + pl[i][1] * y + pl[i][2] * z + pl[i][3] + wide[i] < 0; if (out) continue;
        for (const uint16_t *q = s_fxIn + s_fxCell[g][k], *e = s_fxIn + s_fxCell[g][k + 1]; q < e; ++q) { if (*q < c.first) continue; if (*q >= last) break; if (o + 6 > end) return false; const uint16_t b = (g * 1024 + *q) * 4; o[0] = b; o[1] = o[4] = b + 1; o[2] = o[3] = b + 2; o[5] = b + 3; o += 6; }
    }
    s_fxParts += o - to; if (o > to) issue(to, o - to); return true;
}
bool gfxFxLoad(const char *path)
{
    if (s_fxMats) return true; GpHead h; const int f = sceIoOpen(path, SCE_O_RDONLY, 0); if (f < 0) return fail(path, f); if (sceIoRead(f, &h, sizeof h) != sizeof h || h.magic != GP_MAGIC || h.version != GP_VERSION) { sceIoClose(f); return fail("the effects' pictures are of another version", 0); }
    const auto &t = h.s[GP_TEX], &d = h.s[GP_TEXDATA], &m = h.s[GP_MAT], &n = h.s[GP_NAMES]; const unsigned a = (t.bytes + 15) & ~15u, b = a + ((m.bytes + 15) & ~15u);
    uint8_t *q = (uint8_t *)memalign(16, b + n.bytes); SceGxmTexture *x = (SceGxmTexture *)memalign(16, t.count * sizeof *x); s_fxMat = (FxMat *)calloc(m.count, sizeof *s_fxMat); s_fx = (FxFrame *)malloc(sizeof *s_fx * FX_RINGS); s_fxMade = (uint8_t *)memalign(16, FX_RING);
    const bool ok = q && x && s_fxMat && s_fx && s_fxMade && readAt(f, t.at, q, t.bytes) && readAt(f, m.at, q + a, m.bytes) && readAt(f, n.at, q + b, n.bytes); if (!ok) { sceIoClose(f); return fail("reading the effects' pictures", 0); }
    const GpTex *T = (const GpTex *)q; const GfMat *M = (const GfMat *)(q + a); s_fxName = (const char *)q + b;
    for (unsigned i = 0, parts = 0; i < t.count;) // in parts: what is free of the video memory is in pieces
    {
        unsigned e = i + 1; while (e < t.count && (e + 1 < t.count ? T[e + 1].at : d.bytes) - T[i].at <= 2 << 20) ++e; const unsigned from = T[i].at, size = (e < t.count ? T[e].at : d.bytes) - from; Block &b = s_fxArt[parts++]; if (parts > sizeof s_fxArt / sizeof *s_fxArt) { sceIoClose(f); return fail("the effects' pictures are too many", 0); }
        b = block("effects", freeVideo() >= size + (1u << 20) ? VIDEO : MAIN, size); /* the largest maps leave the video memory no room */ if (!b.p) { sceIoClose(f); return false; } if (!readAt(f, d.at + from, b.p, size)) { sceIoClose(f); return fail("reading the effects' pictures", 0); } for (; i < e; ++i) if (!texture(&x[i], (const uint8_t *)b.p - from, T[i], s_fxName + T[i].name)) { sceIoClose(f); return false; }
    }
    const auto &o = h.s[GP_MASK]; if (o.bytes == sizeof(FxRoof)) { void *r = malloc(sizeof(FxRoof)); if (r && readAt(f, o.at, r, sizeof(FxRoof))) s_fxRoof = (const FxRoof *)r; else free(r); }
    sceIoClose(f);
    const VProg *v = vprog("fx"), *c = vprog("fc"); if (!v || !c) return false;
    for (unsigned i = 0; i < m.count; ++i) { FxMat &o = s_fxMat[i]; const GfMat &g = o.g = M[i]; Mat &k = o.m; k.t[0] = &x[g.tex]; if (g.flags & (GF_MARK | GF_WARP)) continue; k.v = g.flags & GF_CLOUD ? c : v; k.f = fprog(g.flags & GF_DOT ? "fxd" : g.flags & GF_ADD ? "fxa" : "fxb", g.blend, k.v); if (!k.f) return false; k.uv = 1; k.blend = g.blend; k.cull = g.cull; k.offset = g.offset; k.sort = g.sort; }
    for (int &u : s_fxUsed) u = -BUFFERS; for (Block &r : s_fxRing) { r = block("effects now", MAIN, FX_RING); if (!r.p) return false; } s_fxBox = block("effect clouds", MAIN, FX_BOX * (4 * sizeof(FxBox) + 12)); if (!s_fxBox.p) return false; fxBoxes(); if (!strstr(vita_args(), "vita_wholeclouds 1")) s_fxPart = block("effect clouds in sight", MAIN, FX_PARTS * 2 * BUFFERS); s_fxMats = m.count; markOpen(); return true;
}
FxFrame *gfxFxFrame(const FxFrame *not_) // one that neither the chip nor the next picture (not_) reads
{
    if (!s_fxMats) return nullptr; int k = 0; while (k < FX_RINGS && (s_fx + k == not_ || (int)s_frame - s_fxUsed[k] < BUFFERS)) ++k; if (k == FX_RINGS) return nullptr; FxFrame &f = s_fx[k]; f.toV = (uint8_t *)s_fxRing[k].p; f.toI = (uint16_t *)(f.toV + FX_VERTS * 32); f.v = s_fxMade; f.i = (uint16_t *)(f.v + FX_VERTS * 32); f.verts = f.indices = f.runs = f.clouds = f.models = 0; return &f; }
bool gfxFxThere(void) { return s_fxMats; }
int gfxFxMany(void) { return s_fxMats; }
bool gfxFxRoofed(int k, const float *p)
{
    if (!s_fxRoof || k < 0 || !(s_fxMat[k].g.flags & GF_OUT)) return false; const FxRoof &r = *s_fxRoof; const int x = (int)((p[0] * r.scale[0] + r.add[0]) * 256), y = (int)((p[1] * r.scale[1] + r.add[1]) * 256); if (x < 0 || y < 0 || x > 255 || y > 255) return false; return p[2] * r.scale[2] + r.add[2] < r.z[y][x] / 255.0f;
}
const char *gfxFxName(int k) { return s_fxName + s_fxMat[k].g.name; }
void gfxFxLight(const float *p, float *o) // R_GetAverageLightingAtPoint: where the sun is not the light that counts, a quarter of the sun's, wherever that is
{
    Own w; const int l = lightAt(p, w); CL sun; memcpy(&sun, s_lampRaw + H.gridSun * sizeof sun, sizeof sun); if (l != H.gridSun) { for (int k = 0; k < 3; ++k) o[k] = sun.diffuse[k] * 0.25f; return; } for (int k = 0; k < 3; ++k) { float x = 0; for (int s = 0; s < 6; ++s) x += w.cube[s][k] * w.cube[s][k]; o[k] = x / 6 * 31.875f + w.lcol[k] * 8; }
}
static void fxKeys(const FxFrame &f, uint32_t *key) // by the PC's sort key; within one, by material, but for key 48 (smoke and the like), where the order they were made in counts. There too light may be added up in any order: between two that cover, one material of it goes together (the arcade's treasure: 300 draws before)
{
    static uint16_t first[1024], turn[1024]; static uint16_t now; if (now > 60000) { now = 0; memset(turn, 0, sizeof turn); } ++now;
    for (int i = 0; i < f.runs; ++i) { const int m = f.run[i].mat & 1023, so = s_fxMat[f.run[i].mat].g.sort; uint32_t g = i; if (so == 48) { if (s_fxMat[f.run[i].mat].g.blend != GP_ADD) ++now; else if (turn[m] == now) g = first[m]; else turn[m] = now, first[m] = i; } key[i] = (uint32_t)(so > 79 ? 79 : so) << 21 | (so != 48 ? (uint32_t)m : g) << 11 | i; } // 2048 runs, 1024 materials
    for (int gap = 364; gap; gap /= 3) for (int i = gap; i < f.runs; ++i) { const uint32_t k = key[i]; int j = i; for (; j >= gap && key[j - gap] > k; j -= gap) key[j] = key[j - gap]; key[j] = k; }
}
static uint64_t s_fxOn[2]; static bool s_fxRooms; void gfxFxRooms(void) { s_fxRooms = s_small && g_gfxStats.cell >= 0 && !s_grNow; memcpy(s_fxOn, s_on, sizeof s_fxOn); } // the rooms the last picture showed
void gfxFxHide(FxFrame *f) // effects behind walls: not drawn
{
    if (!s_fxRooms) return; int n = 0; for (int i = 0; i < f->runs; ++i) { const FxRun r = f->run[i]; float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; for (unsigned k = 0; k < r.count; ++k) { const float *p = (const float *)(f->v + f->i[r.first + k] * 32); for (int e = 0; e < 3; ++e) lo[e] = fminf(lo[e], p[e]), hi[e] = fmaxf(hi[e], p[e]); } uint64_t c[2] = {}; if (boxCells(lo, hi, c, 400) && (c[0] | c[1]) && !((c[0] & s_fxOn[0]) | (c[1] & s_fxOn[1]))) continue; f->run[n++] = r; } f->runs = n;
}
void gfxFxSend(FxFrame *f) // the corners in the order they are drawn in: what has one material is one draw then
{
    static uint32_t key[FX_RUNS]; static FxRun to[FX_RUNS]; fxKeys(*f, key); int n = 0; uint32_t at = 0; memcpy(f->toV, f->v, f->verts * 32);
    for (int k = 0; k < f->runs; ++k) { const FxRun &r = f->run[key[k] & 2047]; if (at + r.count > FX_INDICES) break; memcpy(f->toI + at, f->i + r.first, r.count * 2); if (n && to[n - 1].mat == r.mat && to[n - 1].count + r.count < 65000) to[n - 1].count += r.count; else to[n++] = { r.mat, r.count, at }; at += r.count; }
    memcpy(f->run, to, n * sizeof *to); f->runs = n; f->indices = at; __sync_synchronize();
}
static float *fxSet(const FxMat &m) // the material's programs and numbers; null: they are set already
{
    const bool soft = s_softNow && m.g.feather > 0; if (soft && !m.asked) { m.asked = true; m.sv = vprog(m.g.flags & GF_CLOUD ? "fcs" : "fxs"); if (m.sv) m.sf = fprog(m.g.flags & GF_DOT ? "fxds" : m.g.flags & GF_ADD ? "fxas" : "fxbs", m.g.blend, m.sv); if (!m.sf) printf("VITA no soft smoke: %s\n", g_gfxError); }
    const bool so = soft && m.sf; setMat(m.m, so ? m.sf : nullptr); if (so && S.t[1] != &s_softT) sceGxmSetFragmentTexture(C, 1, S.t[1] = &s_softT); const VProg *v = so ? m.sv : m.m.v; if (S.v != v) { sceGxmSetVertexProgram(C, v->v); S.v = v; S.own = nullptr; } if (S.own == &m) return nullptr; S.own = &m; float *u = uniforms(v, 1); if (v->at[U_VQ] >= 0) memcpy(u + v->at[U_VQ], s_vpWas, 64); const int *at = v->at; const GfMat &g = m.g; auto put = [&](int i, float a, float b, float c, float d) { if (at[i] >= 0) { float *o = u + at[i]; o[0] = a; o[1] = b; o[2] = c; o[3] = d; } };
    put(U_FX, g.flags & GF_FOG ? 1 : 0, g.flags & GF_FADE ? 1 : 0, g.feather, g.eye); put(U_FALL, g.fall[0], g.fall[1], 0, 0); put(U_BEGIN, g.begin[0], g.begin[1], g.begin[2], 0); put(U_END, g.end[0], g.end[1], g.end[2], 0); return u;
}
static uint16_t s_fxOrder[FX_RUNS]; static int s_fxSorts[81];
static void fxSort(const FxFrame &f)
{
    static uint32_t key[FX_RUNS]; fxKeys(f, key); int at = 0; for (int so = 0; so <= 80; ++so) { while (at < f.runs && (int)(key[at] >> 21) < so) ++at; s_fxSorts[so] = at; } for (int i = 0; i < f.runs; ++i) s_fxOrder[i] = key[i] & 2047;
}
static const FxFrame *s_warpSeen; // gfxwarp.h
static void fxDraw(const FxFrame &f, int so)
{
    int first = -1, count = 0, mat = -1; auto flush = [&] { if (first < 0) return; const FxMat &m = s_fxMat[mat]; fxSet(m); stream(f.toV); if (!m.g.depth) sceGxmSetFrontDepthFunc(C, SCE_GXM_DEPTH_FUNC_ALWAYS); issue(f.toI + first, count); if (!m.g.depth) sceGxmSetFrontDepthFunc(C, SCE_GXM_DEPTH_FUNC_LESS_EQUAL); first = -1; };
    for (int k = s_fxSorts[so]; k < s_fxSorts[so + 1]; ++k) { const FxRun &r = f.run[s_fxOrder[k]]; if (s_fxMat[r.mat].g.flags & GF_WARP) continue; if (first >= 0 && r.mat == mat && (int)r.first == first + count) { count += r.count; continue; } flush(); first = r.first; count = r.count; mat = r.mat; } flush();
    for (int k = 0; k < f.clouds; ++k)
    {
        const FxMat &m = s_fxMat[f.cloud[k].mat]; const int s = m.g.sort > 79 ? 79 : m.g.sort; if (s != so) continue; FxCloud c = f.cloud[k];
        if (s_ease) // too much in the picture: far away, where a flake is a dot or less, a few larger ones for many small ones; they cover as much
        {
            float d = 0; for (int e = 0; e < 3; ++e) { const float x = c.m[e][3] - V->eye[e]; d += x * x; } const float dots = hypotf(c.axis[1][0], c.axis[1][1]) / fmaxf(sqrtf(d), 1) / V->tanY * 272, want = 0.4f * s_ease; const int n = c.count;
            if (dots < want && n > 64) { c.count = (uint16_t)fmaxf(64, n * fmaxf(0.15f, dots * dots / (want * want))); const float by = sqrtf((float)n / c.count); for (auto &x : c.axis) for (float &y : x) y *= by; }
        }
        S.own = nullptr; float *u = fxSet(m); const int *at = m.m.v->at; if (at[U_M] >= 0) memcpy(u + at[U_M], c.m, 48); if (at[U_TINT] >= 0) memcpy(u + at[U_TINT], c.colour, 16);
        if (at[U_AXIS] >= 0) for (int a = 0; a < 2; ++a) for (int e = 0; e < 3; ++e) u[at[U_AXIS] + a * 4 + e] = (-V->left[e] * c.axis[a][0] + V->up[e] * c.axis[a][1]) / 2; stream(s_fxBox.p); if (!m.g.depth) sceGxmSetFrontDepthFunc(C, SCE_GXM_DEPTH_FUNC_ALWAYS); if (!fxParts(c)) issue(s_fxBoxI + 6 * (c.first + (c.gauss ? 1024 : 0)), 6 * c.count); if (!m.g.depth) sceGxmSetFrontDepthFunc(C, SCE_GXM_DEPTH_FUNC_LESS_EQUAL); S.own = nullptr;
    }
}
static void fxModels(const FxFrame &f) // splinters, shell cases, pieces: as whatever else moves
{
    static GfxModel g[FX_MODELS]; for (int i = 0; i < f.models && s_owns < OWNS; ++i)
    {
        const FxModel &m = f.model[i]; if (m.shape < 0 || m.shape >= s_map.shapes) continue; const GpShape &sh = s_map.sh[m.shape]; float d2 = 0; for (int k = 0; k < 3; ++k) { const float d = m.m[k][3] - V->eye[k]; d2 += d * d; } d2 /= g_gfxSet.modelRange * g_gfxSet.modelRange; int l = 0; while (l < 4 && sh.dist[l] >= 0 && d2 >= sh.dist[l] * sh.dist[l]) ++l; if (l == 4 || sh.dist[l] < 0) continue;
        GfxModel &o = g[i]; memset(&o, 0, sizeof o); o.shape = m.shape; o.owner = -1; o.bones = &m.m; o.still = true; for (int k = 0; k < 3; ++k) o.light[k] = m.m[k][3]; put(s_map, o, m.shape, l, nullptr);
    }
}
