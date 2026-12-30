// Part of gfx.cpp: what shots, blood and explosions leave on walls. Which picture, how large and how turned comes from the original's effects (EffectsCore/fx_marks.cpp); it is cut out of the walls and
// placed models that are there (R_MarkFragments_Go: the same six planes, the same limit for how steep a wall may lie), on the effects' thread, and is lit by the wall's own picture of light. At most 256, the oldest go first.
enum { MARKS = 256, MARK_VERTS = 6144, MARK_DRAW = 6144, MARK_ASKS = 64, MARK_GRID = 48 };
struct MarkAsk { short mat[2]; volatile bool there; uint8_t c[4]; float org[3], axis[3][3], radius; int age, fade; }; // mat: on walls, on models
struct Mark { float org[3], radius; int vert, verts, indices, made, age, fade, gone; short tex, wall, cell; uint8_t a, now; volatile uint8_t live; }; // wall: its material, for the picture of light; -1 a placed model. gone: the picture in which it went; the chip may still read it for a while
struct MarkGrid { float lo[2], by[2]; uint32_t *from; uint16_t *id; }; // which groups of walls, which models lie over a square of the map
static MarkAsk s_ask[MARK_ASKS]; static volatile unsigned s_askIn, s_askOut; static Mark *s_marks; static unsigned s_markIn, s_markOut; static int s_markVert; static Block s_markV, s_markI[BUFFERS + 1]; static uint16_t *s_markX; static MarkGrid s_markG[2]; static const VProg *s_markP[2]; static const FProg *s_markF[3]; static int s_markNow; float g_markMs[2]; int g_marksMade, g_marksLate;
struct MarkPoint { float p[3], w[3]; };
template <class F> static bool markGrid(MarkGrid &g, unsigned n, F box)
{
    for (int k = 0; k < 2; ++k) g.lo[k] = H.lo[k], g.by[k] = MARK_GRID / fmaxf(1, H.hi[k] - H.lo[k]); g.from = (uint32_t *)calloc(MARK_GRID * MARK_GRID + 1, 4); if (!g.from) return false;
    auto each = [&](unsigned i, auto f) { const float *lo, *hi; if (!box(i, lo, hi)) return; int a[2], b[2]; for (int k = 0; k < 2; ++k) { a[k] = (int)((lo[k] - g.lo[k]) * g.by[k]); b[k] = (int)((hi[k] - g.lo[k]) * g.by[k]); a[k] = a[k] < 0 ? 0 : a[k] >= MARK_GRID ? MARK_GRID - 1 : a[k]; b[k] = b[k] < 0 ? 0 : b[k] >= MARK_GRID ? MARK_GRID - 1 : b[k]; } for (int y = a[1]; y <= b[1]; ++y) for (int x = a[0]; x <= b[0]; ++x) f(y * MARK_GRID + x); };
    for (unsigned i = 0; i < n; ++i) each(i, [&](int c) { ++g.from[c + 1]; }); for (int c = 0; c < MARK_GRID * MARK_GRID; ++c) g.from[c + 1] += g.from[c]; const unsigned all = g.from[MARK_GRID * MARK_GRID]; g.id = (uint16_t *)malloc(2 * all + 2); if (!g.id) { free(g.from); g.from = nullptr; return false; }
    for (unsigned i = 0; i < n; ++i) each(i, [&](int c) { g.id[g.from[c]++] = i; }); for (int c = MARK_GRID * MARK_GRID; c > 0; --c) g.from[c] = g.from[c - 1]; g.from[0] = 0; return true;
}
static void markOpen(void) // after the effects' pictures
{
    bool any = false; for (int i = 0; i < s_fxMats; ++i) any |= (s_fxMat[i].g.flags & GF_MARK) != 0; if (!any || !s_small) return;
    s_markP[0] = vprog("w0"); s_markP[1] = vprog("wk"); if (!s_markP[0] || !s_markP[1]) return; s_markF[0] = fprog("wb", GP_BLEND, s_markP[0]); s_markF[1] = fprog("wbd", GP_BLEND, s_markP[0]); s_markF[2] = fprog("ub", GP_BLEND, s_markP[1]); for (const FProg *f : s_markF) if (!f) { printf("VITA marks: %s\n", g_gfxError); return; }
    s_markV = block("marks", MAIN, MARK_VERTS * sizeof(GpWVert)); if (!s_markV.p) return; for (Block &b : s_markI) { b = block("marks now", MAIN, MARK_DRAW * 2); if (!b.p) return; } s_markX = (uint16_t *)malloc(MARK_VERTS * 3 * 2); Mark *m = (Mark *)calloc(MARKS, sizeof *m); if (!s_markX || !m) return; __sync_synchronize(); s_marks = m;
}
bool gfxMarkAsk(const MarkAskIn &q) // from any thread, one at a time (the effects' lock)
{
    if (!s_marks || !g_gfxSet.marks) return false; const unsigned at = s_askIn; if (at - s_askOut >= MARK_ASKS) { ++g_marksLate; return false; }
    MarkAsk &a = s_ask[at % MARK_ASKS]; a.mat[0] = q.mat[0]; a.mat[1] = q.mat[1]; memcpy(a.c, q.c, 4); memcpy(a.org, q.org, 12); memcpy(a.axis, q.axis, 36); a.radius = q.radius; a.age = q.age; a.fade = q.fade; a.there = true; __sync_synchronize(); s_askIn = at + 1; return true;
}
static int markChop(int n, const MarkPoint *in, MarkPoint *out, const float *pl) // R_ChopWorldPolyBehindPlane
{
    float d[16]; int s[16], front = 0, behind = 0; for (int i = 0; i < n; ++i) { d[i] = dot3(in[i].p, pl) - pl[3]; s[i] = d[i] > 0.5f ? 0 : d[i] >= -0.5f ? 2 : 1; front += s[i] == 0; behind += s[i] == 1; } if (!front) return 0; if (!behind) { memcpy(out, in, n * sizeof *in); return n; } d[n] = d[0]; s[n] = s[0]; int k = 0;
    for (int i = 0; i < n; ++i) { if (s[i] != 1) out[k++] = in[i]; if (s[i] == 2 || s[i + 1] == 2 || s[i + 1] == s[i]) continue; const float t = d[i] / (d[i] - d[i + 1]); const MarkPoint &a = in[i], &b = in[(i + 1) % n]; MarkPoint &o = out[k++]; for (int c = 0; c < 3; ++c) o.p[c] = a.p[c] + (b.p[c] - a.p[c]) * t, o.w[c] = a.w[c] + (b.w[c] - a.w[c]) * t; }
    return k;
}
struct MarkCut { const MarkAsk *a; float pl[6][4], lo[3], hi[3]; GpWVert v[765]; uint16_t x[765]; int nv, nx; };
static bool markRoom(int verts) // as much room in the ring as it needs; the oldest make way, the chip gets the time to be done with them
{
    for (;;)
    {
        while (s_markOut != s_markIn) { const Mark &m = s_marks[s_markOut % MARKS]; if (m.live || (int)s_frame - m.gone <= BUFFERS + 1) break; ++s_markOut; } if (s_markOut == s_markIn) s_markVert = 0; const int first = s_markOut == s_markIn ? -1 : s_marks[s_markOut % MARKS].vert; int at = s_markVert;
        const bool slot = s_markIn - s_markOut < MARKS - 1; bool fits; if (first < 0) fits = true; else if (at >= first) { fits = at + verts <= MARK_VERTS; if (!fits && verts < first) at = 0, fits = true; } else fits = at + verts < first; if (slot && fits) { s_markVert = at; return true; }
        if (!s_marks[s_markOut % MARKS].live) return false; int n = 0; for (unsigned i = s_markOut; i != s_markIn && n < 8; ++i) if (Mark &m = s_marks[i % MARKS]; m.live) m.gone = s_frame, m.live = 0, ++n; return false; // eight at once; the next try comes when the chip is done with them
    }
}
static bool markKeep(MarkCut &c, int tex, int wall)
{
    if (!c.nx) return true; if (!markRoom(c.nv)) { c.nv = c.nx = 0; return false; } const MarkAsk &a = *c.a; Mark &m = s_marks[s_markIn % MARKS]; memcpy(m.org, a.org, 12); m.radius = a.radius; m.vert = s_markVert; m.verts = c.nv; m.indices = c.nx; m.made = s_markNow; m.age = a.age; m.fade = a.fade; m.tex = tex; m.wall = wall; m.a = m.now = a.c[3]; float p[3]; for (int k = 0; k < 3; ++k) p[k] = a.org[k] + a.axis[0][k] * 2; m.cell = gfxCellAt(p);
    memcpy((GpWVert *)s_markV.p + m.vert, c.v, c.nv * sizeof *c.v); for (int i = 0; i < c.nx; ++i) s_markX[m.vert * 3 + i] = m.vert + c.x[i]; s_markVert += c.nv; __sync_synchronize(); m.live = 1; ++s_markIn; ++g_marksMade; c.nv = c.nx = 0; return true;
}
static void markTri(MarkCut &c, const float (*p)[3], const uint16_t (*lm)[2], const uint8_t *col) // one corner of a wall: what of it lies within the mark
{
    for (int k = 0; k < 3; ++k) { if (p[0][k] < c.lo[k] && p[1][k] < c.lo[k] && p[2][k] < c.lo[k]) return; if (p[0][k] > c.hi[k] && p[1][k] > c.hi[k] && p[2][k] > c.hi[k]) return; }
    float e[3], g[3], n[3]; for (int k = 0; k < 3; ++k) e[k] = p[0][k] - p[1][k], g[k] = p[2][k] - p[1][k]; n[0] = e[1] * g[2] - e[2] * g[1]; n[1] = e[2] * g[0] - e[0] * g[2]; n[2] = e[0] * g[1] - e[1] * g[0]; const float d = dot3(n, c.a->axis[0]), nn = dot3(n, n); if (d < 0 || nn * 0.25f > d * d || nn == 0) return;
    MarkPoint q[2][14]; memset(q[0], 0, sizeof *q[0] * 3); for (int i = 0; i < 3; ++i) memcpy(q[0][i].p, p[i], 12), q[0][i].w[i] = 1; int k = 3, s = 0; for (const float *pl : c.pl) { k = markChop(k, q[s], q[s ^ 1], pl); if (!k) return; s ^= 1; } if (k < 3 || c.nv + k > 765 || c.nx + 3 * (k - 2) > 765) return;
    const float l = 1 / sqrtf(nn); for (float &x : n) x *= l; const float *t = c.a->axis[1]; const float b[3] = { t[1] * n[2] - t[2] * n[1], t[2] * n[0] - t[0] * n[2], t[0] * n[1] - t[1] * n[0] }; const float by = 0.5f / c.a->radius; for (int i = 2; i < k; ++i) { c.x[c.nx++] = c.nv; c.x[c.nx++] = c.nv + i - 1; c.x[c.nx++] = c.nv + i; }
    for (int i = 0; i < k; ++i) { const MarkPoint &m = q[s][i]; GpWVert &o = c.v[c.nv++]; memcpy(o.p, m.p, 12); float r[3]; for (int j = 0; j < 3; ++j) r[j] = m.p[j] - c.a->org[j]; o.uv[0] = (int16_t)((dot3(r, t) * by + 0.5f) * 16384); o.uv[1] = (int16_t)((dot3(r, b) * by + 0.5f) * 16384); for (int j = 0; j < 2; ++j) o.lm[j] = lm ? (uint16_t)(m.w[0] * lm[0][j] + m.w[1] * lm[1][j] + m.w[2] * lm[2][j] + 0.5f) : 0; memcpy(o.c, col, 4); }
}
template <class V, class F> static void markPart(const uint8_t *base, unsigned stride, const uint16_t *index, int count, V *room, int rooms, F f) // the corners lie in memory the processor reads slowly: in pieces, each point once
{
    static uint16_t x[384 * 3]; for (int at = 0; at < count;) { const int n = count - at < 384 * 3 ? count - at : 384 * 3; memcpy(x, index + at, n * 2); at += n; int lo = 65535, hi = 0; for (int i = 0; i < n; ++i) lo = x[i] < lo ? x[i] : lo, hi = x[i] > hi ? x[i] : hi; const bool all = hi - lo < rooms; if (all) for (int i = lo; i <= hi; ++i) memcpy(room + i - lo, base + stride * i, sizeof(V)); for (int i = 0; i + 2 < n; i += 3) { V v[3]; for (int k = 0; k < 3; ++k) if (all) v[k] = room[x[i + k] - lo]; else memcpy(v + k, base + stride * x[i + k], sizeof(V)); f(v); } }
}
static bool markMake(const MarkAsk &a) // false: no room yet, nothing done
{
    const int made = g_marksMade;
    static MarkCut c; static union { struct { float p[3]; int16_t uv[2]; uint16_t lm[2]; } w[1024]; struct { int16_t p[4], uv[2]; int8_t n[4]; } m[1024]; } room; c.a = &a; c.nv = c.nx = 0;
    for (int i = 0; i < 6; ++i) { const float *n = a.axis[i / 2], s = i & 1 ? -1 : 1; for (int k = 0; k < 3; ++k) c.pl[i][k] = n[k] * s; c.pl[i][3] = dot3(n, a.org) * s - a.radius; } for (int k = 0; k < 3; ++k) { const float o = (fabsf(a.axis[0][k]) + fabsf(a.axis[1][k]) + fabsf(a.axis[2][k])) * a.radius; c.lo[k] = a.org[k] - o; c.hi[k] = a.org[k] + o; }
    static short did[512]; auto each = [&](const MarkGrid &g, auto f) { int n = 0, x[2], y[2]; for (int k = 0; k < 2; ++k) { int &p = k ? y[0] : x[0], &q = k ? y[1] : x[1]; p = (int)((c.lo[k] - g.lo[k]) * g.by[k]); q = (int)((c.hi[k] - g.lo[k]) * g.by[k]); p = p < 0 ? 0 : p; q = q >= MARK_GRID ? MARK_GRID - 1 : q; } for (int v = y[0]; v <= y[1]; ++v) for (int u = x[0]; u <= x[1]; ++u) for (uint32_t i = g.from[v * MARK_GRID + u]; i < g.from[v * MARK_GRID + u + 1]; ++i) { const int id = g.id[i]; bool was = false; if (x[0] != x[1] || y[0] != y[1]) for (int k = 0; k < n; ++k) was |= did[k] == (short)id; if (!was) if (f(id)) if (n < 512) did[n++] = id; } };
    const auto over = [&](const float *lo, const float *hi) { return lo[0] <= c.hi[0] && hi[0] >= c.lo[0] && lo[1] <= c.hi[1] && hi[1] >= c.lo[1] && lo[2] <= c.hi[2] && hi[2] >= c.lo[2]; }; static unsigned found[64]; int n = 0;
    if (a.mat[0] >= 0) each(s_markG[0], [&](int i) { const GpCluster &q = s_cl[s_br[0].first + i]; if (!over(q.lo, q.hi)) return false; const Mat &m = s_mat[q.mat]; if (m.sort || !m.page || m.f->name[0] != 'w' || m.bare) return true; if (n < 64) found[n++] = s_br[0].first + i; return true; });
    for (int i = 0; i < n; ++i) for (int k = i + 1; k < n; ++k) { const Mat &p = s_mat[s_cl[found[i]].mat], &q = s_mat[s_cl[found[k]].mat]; if (i + 1 < n && q.page == p.page && q.lamp == p.lamp) { std::swap(found[i + 1], found[k]); break; } } // those with the same picture of light behind each other
    bool ok = true; for (int i = 0; i < n; ++i) { const GpCluster &q = s_cl[found[i]]; const Mat &m = s_mat[q.mat]; markPart(s_wv + q.base, m.v->stride, s_wi + q.index, q.count, room.w, 1024, [&](const auto *v) { float p[3][3]; uint16_t lm[3][2]; for (int k = 0; k < 3; ++k) memcpy(p[k], v[k].p, 12), memcpy(lm[k], v[k].lm, 4); markTri(c, p, lm, a.c); }); const Mat *next = i + 1 < n ? &s_mat[s_cl[found[i + 1]].mat] : nullptr; if (!next || next->page != m.page || next->lamp != m.lamp) ok &= markKeep(c, a.mat[0], q.mat); }
    n = 0; if (a.mat[1] >= 0) each(s_markG[1], [&](int i) { const GpInst &q = s_in[i]; if (!over(q.lo, q.hi)) return false; if (n < 64) found[n++] = i; return true; });
    for (int i = 0; i < n; ++i)
    {
        const GpInst &in = s_in[found[i]]; const GpShape &sh = s_sh[in.shape]; const float *lamp = in.light ? s_lamp[in.light - 1] : nullptr, *to = in.ldir; if (in.light && in.light == s_sunLamp) lamp = s_sun, to = s_sunDir; float M[3][4]; for (int r = 0; r < 3; ++r) { for (int k = 0; k < 3; ++k) M[r][k] = in.m[r][k] * sh.scale; M[r][3] = in.m[r][3] + dot3(in.m[r], sh.org); }
        for (int k = 0; k < sh.parts[0]; ++k) { const GpPart &q = s_part[sh.part[0] + k]; const Mat &m = s_mat[q.mat]; if (m.sort || m.bare || m.screen || m.f->name[0] != 'm') continue; markPart(s_sv + q.base, sizeof(GpSVert), s_si + q.index, q.count, room.m, 1024, [&](const auto *v)
        {
            float p[3][3]; for (int j = 0; j < 3; ++j) for (int r = 0; r < 3; ++r) p[j][r] = M[r][0] * v[j].p[0] + M[r][1] * v[j].p[1] + M[r][2] * v[j].p[2] + M[r][3]; for (int r = 0; r < 3; ++r) if ((p[0][r] < c.lo[r] && p[1][r] < c.lo[r] && p[2][r] < c.lo[r]) || (p[0][r] > c.hi[r] && p[1][r] > c.hi[r] && p[2][r] > c.hi[r])) return;
            float w[3]; for (int r = 0; r < 3; ++r) { w[r] = 0; for (int j = 0; j < 3; ++j) w[r] += M[r][0] * v[j].n[0] + M[r][1] * v[j].n[1] + M[r][2] * v[j].n[2]; } const float l = sqrtf(dot3(w, w)); if (l > 0) for (float &x : w) x /= l; const float to_ = dot3(w, to); uint8_t col[4]; col[3] = a.c[3]; // the light there, as the models' program works it out; root / 2.5
            for (int r = 0; r < 3; ++r) { float L = 0; for (int s = 0; s < 3; ++s) L += w[s] * w[s] * in.cube[s * 2 + (w[s] > 0 ? 0 : 1)][r] * (1 / 255.0f); L = L * L * (31.875f / 8) + (lamp && to_ > 0 ? to_ * lamp[r] * in.lpow / 8 : 0); const float q = sqrtf(L) / 2.5f * a.c[r]; col[r] = q > 255 ? 255 : (uint8_t)q; } markTri(c, p, nullptr, col);
        }); }
        ok &= markKeep(c, a.mat[1], -1);
    }
    return ok || g_marksMade != made;
}
void gfxMarks(int now) // on the effects' thread, when the picture has what it needs from it
{
    if (!s_marks) return; s_markNow = now; const uint64_t t0 = sceKernelGetProcessTimeWide(); if (!g_gfxSet.marks) { for (unsigned i = s_markOut; i != s_markIn; ++i) if (Mark &m = s_marks[i % MARKS]; m.live) m.gone = s_frame, m.live = 0; s_askOut = s_askIn; return; }
    for (unsigned i = s_markOut; i != s_markIn; ++i) { Mark &m = s_marks[i % MARKS]; if (!m.live || m.age <= 0) continue; const int old = now - m.made; if (old >= m.age) { m.gone = s_frame; m.live = 0; continue; } if (old <= m.fade) continue; const uint8_t a = (uint8_t)(m.a * (1 - (old - m.fade) / (float)(m.age - m.fade))); if (a + 3 < m.now) { m.now = a; GpWVert *v = (GpWVert *)s_markV.p + m.vert; for (int k = 0; k < m.verts; ++k) v[k].c[3] = a; } } // FX_MarkGetFadedAlpha
    if (s_askOut == s_askIn) return;
    if (!s_markG[0].from) { const bool ok = markGrid(s_markG[0], s_br[0].count, [](unsigned i, const float *&lo, const float *&hi) { const GpCluster &c = s_cl[s_br[0].first + i]; lo = c.lo; hi = c.hi; return s_mat[c.mat].sort == 0; }) && markGrid(s_markG[1], count(GP_INST), [](unsigned i, const float *&lo, const float *&hi) { lo = s_in[i].lo; hi = s_in[i].hi; return !s_in[i].pad[0]; }); if (!ok) { printf("VITA marks: no memory\n"); s_marks = nullptr; return; } printf("VITA marks: %u and %u places of walls and models in squares, %d ms\n", s_markG[0].from[MARK_GRID * MARK_GRID], s_markG[1].from[MARK_GRID * MARK_GRID], (int)((sceKernelGetProcessTimeWide() - t0) / 1000)); }
    while (s_askOut != s_askIn && sceKernelGetProcessTimeWide() - t0 < 1500) { MarkAsk &a = s_ask[s_askOut % MARK_ASKS]; if (!a.there) break; const uint64_t t = sceKernelGetProcessTimeWide(); if (!markMake(a)) break; a.there = false; __sync_synchronize(); s_askOut = s_askOut + 1; const float ms = (sceKernelGetProcessTimeWide() - t) / 1000.0f; g_markMs[0] += (ms - g_markMs[0]) * 0.1f; if (ms > g_markMs[1]) g_markMs[1] = ms; }
}
static void markDraw(void) // with the walls' own decals
{
    if (!s_marks || !g_gfxSet.marks || s_grNow || s_markIn == s_markOut) return; static uint32_t key[MARKS]; int n = 0; const float wide = SW * 0.5f / V->tanX;
    for (unsigned i = s_markOut; i != s_markIn; ++i) { const Mark &m = s_marks[i % MARKS]; if (!m.live) continue; __sync_synchronize(); if (m.cell >= 0 && g_gfxStats.cell >= 0 && !(s_on[m.cell >> 6] >> (m.cell & 63) & 1)) continue; float d[3]; for (int k = 0; k < 3; ++k) d[k] = m.org[k] - V->eye[k]; const float f = dot3(d, V->fwd), r = m.radius * 1.75f; if (f < -r) continue; const float x = dot3(d, V->left), y = dot3(d, V->up), z = f > 1 ? f : 1; if (fabsf(x) > z * V->tanX + r * (1 + V->tanX) || fabsf(y) > z * V->tanY + r * (1 + V->tanY) || m.radius * wide < z * 0.5f) continue; const Mat *w = m.wall >= 0 ? &s_mat[m.wall] : nullptr; key[n++] = (uint32_t)(w ? 1 + (w->page - s_tex) % 127 : 0) << 24 | (uint32_t)m.tex << 8 | i % MARKS; }
    if (!n) return; std::sort(key, key + n); uint16_t *I = (uint16_t *)s_markI[s_frame % (BUFFERS + 1)].p; int at = 0;
    for (int i = 0; i < n;)
    {
        const Mark &m = s_marks[key[i] & 255]; const Mat *w = m.wall >= 0 ? &s_mat[m.wall] : nullptr; const int from = at; int k = i; for (; k < n; ++k) { const Mark &o = s_marks[key[k] & 255]; const Mat *q = o.wall >= 0 ? &s_mat[o.wall] : nullptr; if (o.tex != m.tex || !w != !q || (w && (q->page != w->page || q->lamp != w->lamp)) || at + o.indices > MARK_DRAW) break; memcpy(I + at, s_markX + o.vert * 3, o.indices * 2); at += o.indices; } if (k == i) break; i = k;
        Mat t = {}; t.v = s_markP[!w]; t.f = s_markF[!w ? 2 : w->lamp ? 1 : 0]; t.t[0] = s_fxMat[m.tex].m.t[0]; if (w) t.page = w->page, t.change = w->change, t.lamp = w->lamp; t.uv = 1 / 16384.0f; t.offset = 1; setMat(t); if (S.v != t.v) sceGxmSetVertexProgram(C, t.v->v), S.v = t.v; S.own = nullptr; uniforms(t.v, t.uv); stream(s_markV.p); issue(I + from, at - from);
    }
}
