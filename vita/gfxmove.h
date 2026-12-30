// Part of gfx.cpp: what moves (zombies, doors' models, perk machines, weapons): light from the PC's light grid, bones, rooms.
#include "lamp.h"
static const GpSkin *s_skin; static const GpBase *s_base; static const uint8_t *s_weight, *s_gridRaw, (*s_gridCube)[6][4]; static const uint16_t *s_gridRow; static const GpGridPoint *s_gridAt; static const uint8_t *s_lampRaw;
struct Set { const GpShape *sh; const GpPart *part; const Mat *mat; const GpSkin *skin; const GpBase *base; const uint8_t *sv, *weight; const uint16_t *si; int shapes; }; static Set s_map;
struct Own { const Set *set; float m[3][4], cube[6][4], ldir[4], lcol[4], air[4]; const void *bones; const GpShape *shape; const GfxModel *from; int flash; };
enum { OWNS = 176, BONES = 3072 }; static Own s_own[OWNS]; static int s_owns; static Block s_bone; static float *s_boneAt; static int s_bones;

// the four grid points of one row (R_GetLightGridSampleEntryQuad); none: which colours count where there is no point: 1 beside and above, 0 below the lowest
static void gridQuad(const unsigned *pos, const GpGridPoint **e, int &none)
{
    for (int i = 0; i < 4; ++i) e[i] = nullptr;
    const unsigned ri = pos[H.gridRow] - H.gridLo[H.gridRow]; if (ri >= (unsigned)count(GP_GRIDROW) || s_gridRow[ri] == 0xFFFF) return;
    const uint8_t *row = s_gridRaw + 4 * s_gridRow[ri]; uint16_t h[4]; memcpy(h, row, 8); unsigned first; memcpy(&first, row + 8, 4); const bool big = h[3] > 255; const int c0 = (int)pos[H.gridCol] - h[0]; if ((unsigned)c0 + 1 > h[1]) return; if (pos[2] - h[2] + 1 > h[3]) { if (pos[2] < h[2]) none = 0; return; }
    for (int n = 0; n < 2; ++n)
    {
        int c = c0 + n; if (c < 0 || c >= h[1]) continue; const uint8_t *r = row + 12; unsigned f = first;
        while (c >= r[0]) { c -= r[0]; f += r[1] * r[0]; r += r[1] ? 3 + big : 2; } if (!r[1]) { if (!n && c0 + 1 < h[1] && pos[2] - h[2] < unsigned(r[4] | (big ? r[5] << 8 : 0)) + r[3]) none = 0; continue; }
        const int z0 = (int)pos[2] - h[2] - r[2] - (big ? r[3] << 8 : 0); if ((!n || c0 < 0) && z0 < 0 && pos[2] - h[2] != ~0u) none = 0; for (int k = 0; k < 2; ++k) if (z0 + k >= 0 && z0 + k < r[1]) e[2 * n + k] = s_gridAt + f + c * r[1] + z0 + k;
    }
}
// The light at a place: six sides and the one primary light that reaches it, whose number it gives back (R_GetLightingAtPoint; points behind a wall count only when there is no other, the PC looks along a line).
static int lightAt(const float *p, Own &o)
{
    memset(o.cube, 0, sizeof o.cube); memset(o.ldir, 0, sizeof o.ldir); memset(o.lcol, 0, sizeof o.lcol); if (!count(GP_GRIDPOINT)) { for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) o.cube[s][k] = 0.3f; return 0; }
    const float g[3] = { (p[0] + 131072) / 32, (p[1] + 131072) / 32, (p[2] + 131072) / 64 }; unsigned pos[3] = { (unsigned)g[0], (unsigned)g[1], (unsigned)g[2] }; const float a = g[H.gridRow] - pos[H.gridRow], b = g[H.gridCol] - pos[H.gridCol], c = g[2] - pos[2];
    const GpGridPoint *e[8]; int none = 1; gridQuad(pos, e, none); ++pos[H.gridRow]; gridQuad(pos, e + 4, none); float w[8], sum = 0, most = 0; bool clear = false; int best = 0;
    for (int i = 0; i < 8; ++i) { w[i] = (i & 4 ? a : 1 - a) * (i & 2 ? b : 1 - b) * (i & 1 ? c : 1 - c); if (!e[i] || w[i] < 0.001f) w[i] = 0; else clear |= !e[i]->trace; }
    for (int i = 0; i < 8; ++i) { if (w[i] && clear && e[i]->trace) w[i] = 0; if (!w[i]) continue; sum += w[i]; const int l = e[i]->light; if (best ? l && (best == 255 || (l != 255 && w[i] > most)) : true) most = w[i], best = l; }
    float yes = 0, no = 0; if (sum <= 0) { best = 255; const uint8_t (*q)[4] = s_gridCube[none < count(GP_GRIDCUBE) ? none : 0]; for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) o.cube[s][k] = q[s][k] * q[s][k] / 65025.0f; } // no point near (a helicopter in the air): R_ExtrapolateLightingAtPoint, in the sun
    for (int i = 0; i < 8; ++i) if (w[i]) { const uint8_t (*q)[4] = s_gridCube[e[i]->cube]; const float x = w[i] / (sum * 65025.0f); for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) o.cube[s][k] += x * q[s][k] * q[s][k]; if (e[i]->light == best) yes += w[i]; else if (!e[i]->light || (e[i]->light == 255 && best)) no += w[i]; }
    for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) o.cube[s][k] = sqrtf(o.cube[s][k]);
    if (best == 255) best = H.gridSun; if (!best || best >= count(GP_LAMP)) return best; CL l; memcpy(&l, s_lampRaw + best * sizeof l, sizeof l); V3 to; const float x = reach(l, v3(p), to) * (no == 0 ? 1 : yes / (yes + no)) / 8; const float *col = s_lampOf[best] ? s_lamp[s_lampOf[best] - 1] : l.diffuse; if (s_sunLamp && s_lampOf[best] == s_sunLamp) col = s_sun, to = { s_sunDir[0], s_sunDir[1], s_sunDir[2] };
    o.ldir[0] = to.x; o.ldir[1] = to.y; o.ldir[2] = to.z; for (int k = 0; k < 3; ++k) o.lcol[k] = col[k] * x; return best;
}
static bool around(const float *lo, const float *hi, bool exact) // in any room that is seen; exact: by the map's tree, else by the rooms' boxes
{
    if (g_gfxStats.cell < 0) return true; if (exact) { uint64_t c[2] = {}; if (boxCells(lo, hi, c, 200) && (c[0] | c[1])) return seenIn(c, lo, hi); } // inside a wall: by the rooms' boxes
    for (int w = 0; w < 2; ++w) for (uint64_t b = s_on[w]; b; b &= b - 1) { const int i = w * 64 + __builtin_ctzll(b); const GpCell &c = s_cell[i]; const Seen &s = s_seen[i]; if (lo[0] <= c.hi[0] && hi[0] >= c.lo[0] && lo[1] <= c.hi[1] && hi[1] >= c.lo[1] && lo[2] <= c.hi[2] && hi[2] >= c.lo[2] && inside(s.side[0], lo, hi) && inside(s.side[1], lo, hi) && inside(s.side[2], lo, hi) && inside(s.side[3], lo, hi)) return true; }
    return false;
}
static void airAt(const float *p, Own &o) // the fog of shaders/world.cg at one place, for a whole figure
{
    const float *A = s_fog[0], *B = s_fog[1], r[3] = { p[0] - V->eye[0], p[1] - V->eye[1], p[2] - V->eye[2] }, d = sqrtf(dot3(r, r)), k = A[3] * r[2], t = k + A[0], g = t < 0 ? expf(t) : t + 1, h = fabsf(k) < 0.0001f ? fminf(1, fmaxf(0, B[0])) : (g - B[0]) / k, f = fminf(1, exp2f(h * A[1] * d + A[2])), vis = 1 - B[1] * (1 - f);
    for (int i = 0; i < 3; ++i) o.air[i] = s_fog[2][i] * (1 - vis); o.air[3] = s_eye[3] * vis;
}
static bool s_filmOn; static Mat s_filmMat; static const Mat *filmOver(const Mat &m, const Own &o) // the film on somebody's glasses, in a door's window: only when there is one and the scripts turn it on for this thing
{
    const float (*v)[4] = o.from->vec; if (!s_filmOn || !v || (m.over == 1 ? v[0][1] : v[0][0]) <= 0) return nullptr; const FProg *f = fprog(m.over == 1 ? "mo" : "mq", GP_BLEND, m.v); if (!f) return nullptr;
    s_filmMat = m; s_filmMat.f = f; s_filmMat.over = 0; s_filmMat.film = 4 + m.over; s_filmMat.t[1] = m.over == 1 ? m.t[1] : &s_filmT; s_filmMat.t[0] = &s_filmT; s_filmMat.lamp = nullptr; s_filmMat.zwrite = 0; s_filmMat.gloss = 0; s_filmMat.blend = GP_BLEND; return &s_filmMat;
}
static GunLook s_wear = { 0, {}, {}, {}, {}, {}, { 1, 0, 0, 0 } }; // what the gun in the hand wears
static void movedPart(const Own &o, int part, const Mat *use = nullptr)
{
    const Set &T = *o.set; const GpPart &p = T.part[part]; if (!use && T.mat[p.mat].over) if (const Mat *f = filmOver(T.mat[p.mat], o)) { if (T.mat[p.mat].over == 1) { Mat keep = T.mat[p.mat]; keep.over = 0; movedPart(o, part, &keep); } movedPart(o, part, f); return; } const Mat &m = use ? *use : T.mat[p.mat]; const int fl = !use && o.flash ? flashFor(m, o.flash) : 0; setMat(m, fl ? m.gf[fl > 15] : nullptr); const VProg *v = fl ? m.gv[fl > 15] : m.v; const bool prog = S.v != v; if (prog) { sceGxmSetVertexProgram(C, v->v); S.v = v; S.own = nullptr; }
    if (S.own != &o || S.uv != m.uv || m.runs || (m.gloss && S.spec != &m))
    {
        S.own = &o; S.spec = &m; float *u = uniforms(v, m.uv); const int *at = v->at; if (fl) flashPut(u, v, fl, s_flash); if (m.runs == 3 && at[U_UV] >= 0) flip(m, u + at[U_UV] + 1), S.uv = -1; else if (m.runs == 4 && at[U_UV] >= 0) { u[at[U_UV] + 1] = m.slide[0]; u[at[U_UV] + 2] = m.slide[1]; S.uv = -1; if (at[U_TINT] >= 0) memcpy(u + at[U_TINT], s_wear.colour, 16); } if (at[U_M] >= 0) memcpy(u + at[U_M], o.m, 48); if (at[U_CUBE] >= 0) { memcpy(u + at[U_CUBE], o.cube, 96); memcpy(u + at[U_LDIR], o.ldir, 16); memcpy(u + at[U_LCOL], o.lcol, 16); } if (at[U_AIR] >= 0) memcpy(u + at[U_AIR], o.air, 16); if (at[U_AXIS] >= 0 && H.gridSun < count(GP_LAMP)) { CL l; memcpy(&l, s_lampRaw + H.gridSun * sizeof l, sizeof l); V3 to; reach(l, v3(o.from->light), to); float *q = u + at[U_AXIS]; q[0] = to.x; q[1] = to.y; q[2] = to.z; q[3] = 0; } // clouds
        if (at[U_SPEC] >= 0) { const float g = m.gloss / 255.0f; float *q = u + at[U_SPEC]; for (int k = 0; k < 3; ++k) { float x = 0; for (int s = 0; s < 6; ++s) x += o.cube[s][k] * o.cube[s][k]; q[k] = x / 6 * 31.875f * o.air[3] * g * g; } q[3] = m.edge / 16.0f; } // the PC dims the cube by the mean light of the place
        if (v->bones >= 0) sceGxmSetVertexUniformBuffer(C, v->bones, o.bones);
    }
    if (m.film) { float x = 0; if (m.film == 6) for (int k = 0; k < 3; ++k) for (int s = 0; s < 6; ++s) x += o.cube[s][k] * o.cube[s][k]; filmSet(m, o.from->film, o.from->vec, x / 18 * 31.875f * o.air[3]); } stream(T.sv + p.base); if (v->bones >= 0) sceGxmSetVertexStream(C, 1, T.weight + T.skin[o.shape->skin + part - o.shape->part[0]].weights); issue(T.si + p.index, p.count);
}
// One model of the picture: its light, its bones for the chip, its parts; what shows through waits for its turn.
static void put(const Set &T, const GfxModel &g, int shape, int l, const Own *same)
{
    const GpShape &sh = T.sh[shape]; const int bones = sh.moves ? sh.bones : 1; if (s_owns == OWNS || s_bones + bones > BONES) return; Own &o = s_own[s_owns++]; o.set = &T; o.shape = &sh; o.from = &g; if (!s_flashes || g.hot) o.flash = 0; else if (same) o.flash = same->flash; else if (&T == &s_map) o.flash = flashAt(g.lo, g.hi, s_flash); else { float lo[3], hi[3]; for (int k = 0; k < 3; ++k) lo[k] = g.light[k] - 20, hi[k] = g.light[k] + 20; o.flash = flashAt(lo, hi, s_flash); } if (same) memcpy(&o.cube, &same->cube, sizeof o.cube + 48); else if (g.hot) { for (int s = 0; s < 6; ++s) for (int k = 0; k < 4; ++k) o.cube[s][k] = 4000; memset(o.ldir, 0, sizeof o.ldir); memset(o.lcol, 0, sizeof o.lcol); o.air[0] = o.air[1] = o.air[2] = 0; o.air[3] = s_eye[3]; } /* infrared_white */ else { lightAt(g.light, o); airAt(g.light, o); }
    float *b = sh.moves ? s_boneAt + 12 * s_bones : &o.m[0][0]; o.bones = b; if (sh.moves) s_bones += bones; // the points' own scale goes into each bone
    if (g.ready) memcpy(b, g.bones, bones * 48); else for (int k = 0; k < bones; ++k) for (int r = 0; r < 3; ++r, b += 4) { const float *q = g.bones[g.still ? 0 : k][r]; const float x[4] = { q[0] * sh.scale, q[1] * sh.scale, q[2] * sh.scale, q[3] + dot3(q, sh.org) }; memcpy(b, x, 16); }
    ++g_gfxStats.models; const bool there = s_grNow && &T == &s_map && roomHas(g); for (int k = 0; k < sh.parts[l]; ++k)
    {
        const int p = sh.part[l] + k; if (!T.mat[T.part[p].mat].t[0]) continue; if (there && T.mat[T.part[p].mat].sort < 10 && !T.mat[T.part[p].mat].screen) continue; if (sh.moves) { const GpSkin &q = T.skin[sh.skin + p - sh.part[0]]; int gone = 0; for (int w = 0; w < 5; ++w) gone |= q.bits[w] & g.hide[w]; if (gone) continue; }
        const uint8_t so = T.mat[T.part[p].mat].sort; if (so < 10) movedPart(o, p); else if (s_lates < 1024) s_late[s_lates++] = { (uint16_t)(0x8000 | (s_owns - 1)), (uint16_t)p, so };
    }
}
// A crowd close by. In test 3 the real Vita needed 12.2 ms + 0.49 for each 10,000 triangles of the zombies, 24 of them in full detail are 190,000. Since then a point costs a third less
// (air) and fewer are computed (inOrder in the baker). What is left to save, setting "A whole crowd close by": 0: over CROWD[0] triangles the bodies (never the heads) of those farther off than
// CLOSE, and behind the first four, take the next coarser of the game's own models, from the farthest on; 1: never; 2: over CROWD[2] everything of all but the two nearest, two steps if need be.
enum { WHO = 40, CLOSE = 130 }; static const int CROWD[] = { 185000, 0, 107000 }; struct Who { int owner; float d2; int tris[3], less; };
static void crowd(Who *w, int n, int others, int mode) // sorts, sets "less" of each; the state changes slowly, so that nothing flickers
{
    static int steps, calm; for (int i = 1; i < n; ++i) for (int k = i; k > 0 && w[k].d2 > w[k - 1].d2; --k) { const Who t = w[k]; w[k] = w[k - 1]; w[k - 1] = t; }
    int far = 0; while (far < n - (mode ? 2 : 4) && (mode || w[far].d2 > CLOSE * CLOSE)) ++far; const int most = mode ? 2 * far : far; auto less = [&](int i, int s) { return i >= far ? 0 : (s > i) + (s > far + i); }; auto total = [&](int s) { int t = others; for (int i = 0; i < n; ++i) t += w[i].tris[less(i, s)]; return t; };
    if (steps > most) steps = most; while (steps < most && total(steps) > CROWD[mode]) ++steps, calm = 0; if (steps && total(steps - 1) < CROWD[mode] - 8000) { if (++calm > 6) --steps, calm = 0; } else calm = 0;
    for (int i = 0; i < n; ++i) w[i].less = less(i, steps);
}
// Too much in sight although the crowd is as simple as it gets (the campaign's wide places: 250,000 to 600,000 triangles, a real Vita has time for about 200,000): what stands about and what drives takes the
// next of the game's own coarser models nearer by. It vanishes no earlier, the bodies of the living are the crowd's (above). One step at a time, and back only after a while with room to spare.
static int trisOf(const GpShape &sh, int l) { while (l > 0 && (l > 3 || sh.dist[l] < 0)) --l; int t = 0; for (int k = 0; k < sh.parts[l]; ++k) t += s_map.part[sh.part[l] + k].count; return t / 3; }
static float s_deep = -1e30f; static const float EASE[] = { 1, 0.75f, 0.55f, 0.4f, 0.28f, 0.2f, 0.12f }; static int s_ease;
static void easeStep(int last) { static int over, calm; const int wait = 90; const int most = CROWD[g_gfxSet.crowd] ? CROWD[g_gfxSet.crowd] + 15000 : 1 << 30; if (last > most) { calm = 0; if (++over >= 3) { over = 0; if (s_ease < 6) ++s_ease; } return; } over = 0; if (!s_ease || last > most - 45000) { calm = 0; return; } if (++calm >= wait) calm = 0, --s_ease; } // frames
static int eased(const GpShape &sh, float far, int l) { if (!s_ease) return l; const int from = l; for (far /= EASE[s_ease] * EASE[s_ease]; l < 3 && sh.dist[l + 1] >= 0 && far >= sh.dist[l] * sh.dist[l]; ++l); while (l > from && trisOf(sh, l) >= trisOf(sh, l - 1)) --l; return l; } // a few of the game's own coarser ones are not
bool g_gfxHeavy; static struct Heavy { int tris[2], n[2]; } *s_heavy; // vita_heavy (a test): which models cost the most in this picture
static void heavy(int shape, int l, int moves) { if (!s_heavy) s_heavy = (Heavy *)calloc(s_map.shapes, sizeof *s_heavy); if (s_heavy) s_heavy[shape].tris[moves] += trisOf(s_map.sh[shape], l), ++s_heavy[shape].n[moves]; }
static void heavySay(void) { g_gfxHeavy = false; if (!s_heavy) return; for (int k = 0; k < 14; ++k) { int b = 0; for (int i = 1; i < s_map.shapes; ++i) if (s_heavy[i].tris[0] + s_heavy[i].tris[1] > s_heavy[b].tris[0] + s_heavy[b].tris[1]) b = i; Heavy &h = s_heavy[b]; const GpShape &q = s_map.sh[b]; printf("VITA heavy: %6d in %3d still, %6d in %3d moving: %s (%d %d %d %d; to %.0f %.0f %.0f %.0f)\n", h.tris[0], h.n[0], h.tris[1], h.n[1], names(q.name), trisOf(q, 0), trisOf(q, 1), trisOf(q, 2), trisOf(q, 3), q.dist[0], q.dist[1], q.dist[2], q.dist[3]); h = {}; } free(s_heavy); s_heavy = nullptr; }
static void moved(const GfxModel *M, int n)
{
    s_owns = 0; s_bones = s_bonesFrom; s_boneAt = (float *)s_bone.p + 12 * BONES * (s_frame % BUFFERS); static int8_t lod[256]; static Who who[WHO]; static uint8_t was[1024]; int whos = 0, others = g_gfxStats.tris; const int mode = g_gfxSet.crowd; if (n > 256) n = 256;
    for (int i = 0; i < n; ++i)
    {
        const GfxModel &g = M[i]; lod[i] = -1; if (g.shape < 0 || g.shape >= s_map.shapes || g.hi[2] < s_deep || !around(g.lo, g.hi, true)) continue; const GpShape &sh = s_map.sh[g.shape]; float d2 = 0; for (int k = 0; k < 3; ++k) { const float d = (g.lo[k] + g.hi[k]) / 2 - V->eye[k]; d2 += d * d; } const float d1 = d2; d2 /= g_gfxSet.modelRange * g_gfxSet.modelRange;
        int l = 0; while (l < 4 && sh.dist[l] >= 0 && d2 >= sh.dist[l] * sh.dist[l]) ++l; if (l == 4 || sh.dist[l] < 0) continue; lod[i] = l;
        if (g.owner < 0 || g.owner >= 1024 || !sh.moves || g.still) { others += trisOf(sh, lod[i] = eased(sh, d2, l)); continue; }
        int k = 0; while (k < whos && who[k].owner != g.owner) ++k; if (k == whos) { if (sh.bones < 40 || whos == WHO) { others += trisOf(sh, lod[i] = eased(sh, d2, l)); continue; } who[whos++] = { g.owner, was[g.owner] ? d1 * 1.3f : d1, {}, 0 }; } // bodies first, then what hangs on them
        for (int c = 0; c < 3; ++c) who[k].tris[c] += trisOf(sh, l + (mode ? c : c && sh.bones >= 40));
    }
    g_gfxStats.coarse = 0; g_gfxStats.ease = s_ease; if (mode != 1) crowd(who, whos, others, mode); for (int k = 0; k < whos; ++k) { was[who[k].owner] = who[k].less; g_gfxStats.coarse += who[k].less > 0; }
    for (int i = 0; i < n; ++i)
    {
        if (lod[i] < 0) continue; const GfxModel &g = M[i]; const GpShape &sh = s_map.sh[g.shape]; int l = lod[i]; if (sh.moves && !g.still && (mode || sh.bones >= 40)) for (int k = 0; k < whos; ++k) if (who[k].owner == g.owner) { for (int c = who[k].less; c > 0 && l < 3 && sh.dist[l + 1] >= 0; --c) ++l; break; }
        if (s_ease && !mode && sh.moves && !g.still && sh.bones < 40 && g.owner >= 0 && l == lod[i]) { float d2 = 0; for (int k = 0; k < 3; ++k) { const float d = (g.lo[k] + g.hi[k]) / 2 - V->eye[k]; d2 += d * d; } if (d2 > 250 * 250) l = eased(sh, d2 / (g_gfxSet.modelRange * g_gfxSet.modelRange), l); } // what they carry: eleven rifles were 32,000 triangles
        if (g_gfxHeavy) heavy(g.shape, l, 1); put(s_map, g, g.shape, l, i && s_owns && s_own[s_owns - 1].from == &M[i - 1] && M[i - 1].owner == g.owner ? &s_own[s_owns - 1] : nullptr);
    }
}
// ---- the player's own hands and guns: a small pack each, read by a thread of its own when wanted; six stay ----
// Multiplayer's guns hold all their attachments: more than a room. Of those only what the weapon in the hand shows is read, the rest when a weapon shows it (bake.cpp makes sure that the hungriest one fits).
enum { GUNS = 6, GUN_ID = 0x4000, GUN_PICS = 96 }; bool vita_mp(void); static int s_guns = GUNS; static unsigned s_gunSize = 1792 << 10; struct Gun { char name[48]; volatile int state, more; /* 1 to be read, 2 read, 3 no room left for it */ int hide[5]; bool parts; GunLook look; unsigned end; int at[GUN_PICS]; /* where a picture lies; -1: not read */ unsigned used; uint8_t *room; uint8_t *small; GpHead h; Mat *mat; SceGxmTexture *tex; Set set; }; static Gun s_gun[GUNS]; static Block s_gunRoom; static SceUID s_gunSema = -1; static char s_gunPath[96]; // state: 0 free, 1 to be read, 2 read, 3 ready, 4 there is none
static const int GUN_ART[] = { GP_TEXDATA, GP_SVERT, GP_SINDEX, GP_WEIGHT };
static char s_gunTrouble[128]; const char *gfxGunTrouble(void) { return *s_gunTrouble ? s_gunTrouble : nullptr; } static void gunTrouble(const char *gun, const char *why) { if (!strncmp(gun, "tag_origin", 10)) return; /* a bare joint: empty hands */ snprintf(s_gunTrouble, sizeof s_gunTrouble, "%s %s", gun, why); } // told on the screen
static int partGone(const GpSkin &q, const int *hide) { int gone = 0; for (int w = 0; w < 5; ++w) gone |= q.bits[w] & hide[w]; return gone; }
// The looks (build/<mode>.looks): the camouflages, the sights' dots, the glasses, gold and the Pack-a-Punch's; one small pack for all guns, always there.
static GpHead s_lkH; static uint8_t *s_lkSmall; static SceGxmTexture *s_lkTex; static Block s_lkArt;
bool gfxLooks(const char *path)
{
    const int f = sceIoOpen(path, SCE_O_RDONLY, 0); if (f < 0) return false; GpHead &h = s_lkH; bool ok = sceIoRead(f, &h, sizeof h) == sizeof h && h.magic == GP_MAGIC && h.version == GP_VERSION && h.s[GP_TEXDATA].bytes && h.s[GP_TEXDATA].bytes < 2 << 20; unsigned n = 0;
    if (ok) { for (int i : { GP_NAMES, GP_TEX, GP_MAT }) n += (h.s[i].bytes + 31) & ~15u; s_lkSmall = (uint8_t *)memalign(16, n); s_lkTex = (SceGxmTexture *)memalign(16, h.s[GP_TEX].count * sizeof(SceGxmTexture)); s_lkArt = block("looks", VIDEO, h.s[GP_TEXDATA].bytes); ok = s_lkSmall && s_lkTex && s_lkArt.p && readAt(f, h.s[GP_TEXDATA].at, s_lkArt.p, h.s[GP_TEXDATA].bytes); n = 0; for (int i : { GP_NAMES, GP_TEX, GP_MAT }) if (ok) { ok = readAt(f, h.s[i].at, s_lkSmall + n, h.s[i].bytes); h.s[i].at = n; n += (h.s[i].bytes + 31) & ~15u; } } sceIoClose(f);
    const GpTex *T = (const GpTex *)(s_lkSmall + h.s[GP_TEX].at); for (unsigned i = 0; ok && i < h.s[GP_TEX].count; ++i) ok = texture(&s_lkTex[i], (const uint8_t *)s_lkArt.p, T[i], (const char *)(s_lkSmall + h.s[GP_NAMES].at) + T[i].name);
    if (!ok) { if (s_lkArt.p) unblock(s_lkArt, true); free(s_lkSmall); free(s_lkTex); s_lkSmall = nullptr; s_lkTex = nullptr; } return ok;
}
static const SceGxmTexture *lookPic(const char *n) { if (!s_lkSmall || !n) return nullptr; const char *N = (const char *)(s_lkSmall + s_lkH.s[GP_NAMES].at); const GpTex *T = (const GpTex *)(s_lkSmall + s_lkH.s[GP_TEX].at); for (unsigned i = 0; i < s_lkH.s[GP_TEX].count; ++i) if (!strcasecmp(N + T[i].name, n)) return &s_lkTex[i]; return nullptr; }
static const GpMat *lookMat(const char *n) { if (!s_lkSmall) return nullptr; const char *N = (const char *)(s_lkSmall + s_lkH.s[GP_NAMES].at); const GpMat *M = (const GpMat *)(s_lkSmall + s_lkH.s[GP_MAT].at); for (unsigned i = 0; i < s_lkH.s[GP_MAT].count; ++i) if (!strcmp(N + M[i].name, n)) return &M[i]; return nullptr; }
void gfxGunLook(const GunLook &l) { s_wear = l; }
struct Worn { const SceGxmTexture *camo, *pic; const GpMat *metal; }; // of one material: a camouflage; another picture; gold or black
static Worn wears(const Gun &g, const GunLook &l, const GpMat &m)
{
    Worn w = {}; if (!l.id || !s_lkSmall) return w; const char *N = (const char *)(g.small + g.h.s[GP_NAMES].at), *n = N + m.name; const GpTex *T = (const GpTex *)(g.small + g.h.s[GP_TEX].at); if (!strncmp(n, "mc/", 3)) n += 3;
    for (int k = 0; k < 6; ++k) { if (l.gold[k] && !strcasecmp(n, l.gold[k])) w.metal = lookMat("gold"); else if (l.black[k] && !strcasecmp(n, l.black[k])) w.metal = lookMat("black"); if (w.metal) return w; }
    if (m.tex[3]) for (auto &c : l.camo) if (c[0] && !strcasecmp(N + m.tex[3] - 1, c[0]) && (w.camo = lookPic(c[1]))) return w;
    const char *p = N + T[m.tex[0]].name; for (auto &c : l.lens) if (c[0] && !strcasecmp(p, c[0])) w.pic = lookPic(c[1]); if (l.dot[0] && !strcasecmp(p, l.dot[0])) w.pic = lookPic(l.dot[1]); return w;
}
static uint32_t gunSign(const Gun &g, const GunLook &l) { uint32_t h = 0; if (!g.small) return 0; const GpMat *M = (const GpMat *)(g.small + g.h.s[GP_MAT].at); for (unsigned i = 0; i < g.h.s[GP_MAT].count; ++i) { const Worn w = wears(g, l, M[i]); h = h * 31 + (uint32_t)(uintptr_t)w.camo; h = h * 31 + (uint32_t)(uintptr_t)w.pic; h = h * 31 + (uint32_t)(uintptr_t)w.metal; } return h; } // the same for two looks that change nothing here (hands)
template <class F> static void gunPics(const Gun &g, const int *hide, F f) // the pictures of what is not hidden
{
    const GpPart *P = (const GpPart *)(g.small + g.h.s[GP_PART].at); const GpSkin *K = (const GpSkin *)(g.small + g.h.s[GP_SKIN].at); const GpMat *M = (const GpMat *)(g.small + g.h.s[GP_MAT].at); const unsigned n = g.h.s[GP_PART].count, k = g.h.s[GP_SKIN].count; for (unsigned p = 0; p < n; ++p) { if (p < k && partGone(K[p], hide)) continue; const GpMat &m = M[P[p].mat]; const bool bare = m.tex[3] && wears(g, g.look, m).camo; for (int i = 0; i <= m.layers + (m.gloss != 0); ++i) f(m.tex[!i && bare ? 2 : i]); }
}
static bool gunMore(Gun &g, int f, unsigned data) // reads what is shown and not there yet
{
    const GpTex *T = (const GpTex *)(g.small + g.h.s[GP_TEX].at); bool ok = true; gunPics(g, g.hide, [&](int t) { if (g.at[t] >= 0 || !ok) return; const unsigned n = (T[t].bytes + 255) & ~255u; if (g.end + n > s_gunSize || !readAt(f, data + T[t].at, g.room + g.end, T[t].bytes)) { ok = false; return; } g.at[t] = g.end; g.end += n; }); return ok;
}
static void gunRead(Gun &g)
{
    char p[160]; snprintf(p, sizeof p, "%s/%s.gun", s_gunPath, g.name); const int f = sceIoOpen(p, SCE_O_RDONLY, 0); bool ok = f >= 0 && sceIoRead(f, &g.h, sizeof g.h) == sizeof g.h && g.h.magic == GP_MAGIC && g.h.version == GP_VERSION; unsigned art = 0, small = 0, at[GP_SECTIONS]; bool big[GP_SECTIONS] = {};
    if (ok) { for (int i : GUN_ART) big[i] = true; for (int i = 0; i < GP_SECTIONS; ++i) { unsigned &n = big[i] ? art : small; at[i] = n; n += (g.h.s[i].bytes + 255) & ~255u; } g.parts = (art > s_gunSize || g.h.gridPad) && g.h.s[GP_TEX].count <= GUN_PICS; if (g.parts) { unsigned n = 0; for (int i : GUN_ART) if (i != GP_TEXDATA) at[i] = n, n += (g.h.s[i].bytes + 255) & ~255u; art = g.end = n; for (int &x : g.at) x = -1; } g.small = art <= s_gunSize ? (uint8_t *)memalign(16, small + 16) : nullptr; ok = g.small; } const unsigned data = g.h.s[GP_TEXDATA].at;
    for (int i = 0; i < GP_SECTIONS && ok; ++i) { if (g.parts && i == GP_TEXDATA) continue; if (g.h.s[i].bytes) ok = readAt(f, g.h.s[i].at, (big[i] ? g.room : g.small) + at[i], g.h.s[i].bytes); g.h.s[i].at = at[i]; } if (ok && g.parts) { ok = gunMore(g, f, data); g.h.s[GP_TEXDATA].at = data; } if (f >= 0) sceIoClose(f); __sync_synchronize(); if (!ok) printf("VITA no gun picture %s: %s\n", p, f < 0 ? "not on the card" : "another version"), gunTrouble(g.name, f < 0 ? "is not on the card (gfx/guns)" : "is of another version"); g.state = ok ? 2 : 4;
}
static int gunThread(SceSize, void *) { for (;;) { sceKernelWaitSema(s_gunSema, 1, nullptr); for (Gun &g : s_gun) if (g.state == 1) gunRead(g); else if (g.state == 3 && g.more == 1) { char p[160]; snprintf(p, sizeof p, "%s/%s.gun", s_gunPath, g.name); const int f = sceIoOpen(p, SCE_O_RDONLY, 0); const bool ok = f >= 0 && gunMore(g, f, g.h.s[GP_TEXDATA].at); if (f >= 0) sceIoClose(f); __sync_synchronize(); g.more = ok ? 2 : 3; } } return 0; }
// The PC's reflection cubes (build/<map>.env). Which one: the first whose room holds the place, else the nearest (R_CalcReflectionProbeIndex; the PC asks only those of the place's cell, Kino has one).
static Block s_envB; static SceGxmTexture *s_envT; static uint8_t *s_envRaw; static int s_envs;
bool gfxEnv(const char *path)
{
    if (s_envs) return true; GeHead h; const int f = sceIoOpen(path, SCE_O_RDONLY, 0); if (f < 0) return false; if (sceIoRead(f, &h, sizeof h) != sizeof h || h.magic != GE_MAGIC || h.version != GE_VERSION || !h.probes || h.probes > 255 || h.at < sizeof h || h.at > 1 << 20) { sceIoClose(f); return fail("the reflections are of another version", 0); }
    s_envRaw = (uint8_t *)memalign(16, h.at); s_envT = (SceGxmTexture *)memalign(16, h.probes * sizeof *s_envT); s_envB = block("reflections", VIDEO, h.probes * h.bytes); const bool ok = s_envRaw && s_envT && s_envB.p && readAt(f, 0, s_envRaw, h.at) && readAt(f, h.at, s_envB.p, h.probes * h.bytes); sceIoClose(f);
    if (!ok) { if (s_envB.p) unblock(s_envB, true); free(s_envRaw); free(s_envT); s_envRaw = nullptr; s_envT = nullptr; return fail("reading the reflections", 0); }
    for (unsigned i = 0; i < h.probes; ++i) { SceGxmTexture *t = &s_envT[i]; const int e = sceGxmTextureInitCube(t, (uint8_t *)s_envB.p + i * h.bytes, F[4], h.size, h.size, h.levels); if (e < 0) return fail("reflections", e); sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMipFilter(t, SCE_GXM_TEXTURE_MIP_FILTER_ENABLED); } s_envs = h.probes; return true;
}
static const SceGxmTexture *envAt(const float *p)
{
    const GeProbe *P = (const GeProbe *)(s_envRaw + sizeof(GeHead)); const float (*room)[6][4] = (const float(*)[6][4])(P + s_envs); int best = 0; float most = 1e30f;
    for (int i = 0; i < s_envs; ++i) for (unsigned k = 0; k < P[i].rooms; ++k) { const float (*q)[4] = room[P[i].room + k]; int s = 0; while (s < 6 && dot3(q[s], p) + q[s][3] >= 0) ++s; if (s == 6) return &s_envT[i]; }
    for (int i = 0; i < s_envs; ++i) { const float d[3] = { p[0] - P[i].org[0], p[1] - P[i].org[1], p[2] - P[i].org[2] }, x = dot3(d, d); if (x < most) most = x, best = i; } return &s_envT[best];
}
const char *vita_args(void);
static bool gunHangs(Gun &g) // the pictures that are there, hung on their materials; what lacks one is not drawn (put)
{
    const GpTex *T = (const GpTex *)(g.small + g.h.s[GP_TEX].at); const GpMat *M = (const GpMat *)(g.small + g.h.s[GP_MAT].at); const char *N = (const char *)(g.small + g.h.s[GP_NAMES].at); const int nt = g.h.s[GP_TEX].count, nm = g.h.s[GP_MAT].count; static bool there[4096];
    for (int i = 0; i < nt; ++i) { GpTex t = T[i]; there[i] = !g.parts || g.at[i] >= 0; if (g.parts) t.at = g.at[i]; if (there[i] && !texture(&g.tex[i], g.parts ? g.room : g.room + g.h.s[GP_TEXDATA].at, t, N + T[i].name)) return false; }
    for (int i = 0; i < nm; ++i) { const GpMat &m = M[i]; Mat &o = g.mat[i]; bool all = true; const int n = m.layers + (m.gloss != 0); for (int k = 0; k <= n; ++k) o.t[k] = &g.tex[m.tex[k]], all &= there[m.tex[k]]; bool rest = true; for (int k = 1; k <= n; ++k) rest &= there[m.tex[k]]; o.t[3] = m.tex[3] && rest && there[m.tex[2]] ? &g.tex[m.tex[2]] : nullptr; /* the one without its pattern: for gunMats */ if (!all) o.t[0] = nullptr; } return true;
}
static bool gunMats(Gun &g) // each material's programs: with or without the reflections (the setting "Reflections on the gun"), and what the gun wears
{
    const GpMat *M = (const GpMat *)(g.small + g.h.s[GP_MAT].at); const GpProg *R = (const GpProg *)(g.small + g.h.s[GP_PROG].at); static bool dull; // the reflections' programs failed once: guns without them are better than none
    for (unsigned i = 0; i < g.h.s[GP_MAT].count; ++i)
    {
        const GpMat &m = M[i]; Mat &o = g.mat[i]; const Worn w = wears(g, g.look, m); const SceGxmTexture *bare = o.t[3]; o.gloss = m.gloss; o.edge = m.edge; o.layers = m.layers; o.worn = 0; o.runs = !strcmp(R[m.prog].v, "ks") ? 4 : 0; o.slide[0] = m.lightmap / 8.0f; o.slide[1] = m.light / 8.0f; const bool lit = m.layers == 0 && !strncmp(R[m.prog].f, "mr", 2);
        if (w.pic) o.t[0] = w.pic; if (w.metal && lit) { const GpMat &q = *w.metal; o.t[0] = &s_lkTex[q.tex[0]]; if (q.gloss) { o.t[1] = &s_lkTex[q.tex[1]]; o.edge = q.edge; const float x = q.gloss * sqrtf(m.pad ? m.pad / 64.0f : 1); o.gloss = x > 255 ? 255 : (uint8_t)x; } }
        const bool camo = w.camo && bare && lit; if (camo) o.t[0] = bare, o.t[3] = w.camo, o.worn = 1, o.runs = 4; bool on = o.gloss && g_gfxSet.shine && s_envs && !dull; char v[12], f[20];
        for (;; on = false) { snprintf(v, sizeof v, "%.7s%s%s", R[m.prog].v, on ? "e" : "", camo ? "c" : ""); snprintf(f, sizeof f, "%s%s", lit ? on ? "mre" : "mr" : R[m.prog].f, camo ? "c" : ""); o.v = strstr(vita_args(), "vita_dull") && on ? nullptr : vprog(v); o.f = o.v ? fprog(f, m.blend, o.v) : 0; if (o.v && o.f) break; if (!on) return false; dull = true; printf("VITA guns without reflections: %s\n", g_gfxError); }
        if (!on) o.gloss = 0; flashSet(o);
    }
    return true;
}
static bool gunDress(Gun &g) { return gunHangs(g) && gunMats(g); }
static bool gunReady(Gun &g) // on the picture's thread: textures and programs
{
    auto S = [&](int i) { return g.small + g.h.s[i].at; }; const GpTex *T = (const GpTex *)S(GP_TEX); const GpMat *M = (const GpMat *)S(GP_MAT); const int nt = g.h.s[GP_TEX].count, nm = g.h.s[GP_MAT].count; g.tex = (SceGxmTexture *)memalign(16, (nt + 1) * sizeof *g.tex); g.mat = (Mat *)calloc(nm + 1, sizeof *g.mat);
    if (nt > 4096 || !gunHangs(g)) return false; (void)T;
    for (int i = 0; i < nm; ++i) { const GpMat &m = M[i]; Mat &o = g.mat[i]; o.uv = m.uv; o.blend = m.blend; o.cull = m.cull; o.zwrite = m.zwrite; o.offset = m.offset; o.sort = m.sort; } if (!gunMats(g)) return false;
    g.set = { (const GpShape *)S(GP_SHAPE), (const GpPart *)S(GP_PART), g.mat, (const GpSkin *)S(GP_SKIN), (const GpBase *)S(GP_BASE), g.room + g.h.s[GP_SVERT].at, g.room + g.h.s[GP_WEIGHT].at, (const uint16_t *)(g.room + g.h.s[GP_SINDEX].at), (int)g.h.s[GP_SHAPE].count }; return g.set.shapes > 0;
}
bool gfxGuns(const char *path) { snprintf(s_gunPath, sizeof s_gunPath, "%s", path); if (vita_mp()) s_guns = 5, s_gunSize = 2816 << 10; else if (strstr(path, "spguns")) s_guns = 5, s_gunSize = 2176 << 10; /* the missions: guns with more parts, the same memory */ s_gunRoom = block("guns", VIDEO, s_guns * s_gunSize); if (!s_gunRoom.p) { gunTrouble("no", "video memory left for them"); return false; } for (int i = 0; i < s_guns; ++i) s_gun[i].room = (uint8_t *)s_gunRoom.p + i * s_gunSize; s_gunSema = sceKernelCreateSema("guns", 0, 0, 64, nullptr); const SceUID t = sceKernelCreateThread("guns", gunThread, 0x10000100 + 10, 16384, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); return t >= 0 && sceKernelStartThread(t, 0, nullptr) >= 0; }
int gfxGun(const char *name, const int *hide)
{
    if (!s_gunRoom.p) return -1; for (int gi = 0; gi < s_guns; ++gi) { Gun &g = s_gun[gi]; if (g.state == 3 && !g.more && g.look.id != s_wear.id && !strcmp(g.name, name)) { const bool same = gunSign(g, g.look) == gunSign(g, s_wear); g.look = s_wear; if (same) continue; bool miss = false; if (g.parts) gunPics(g, hide, [&](int t) { miss |= g.at[t] < 0; }); memcpy(g.hide, hide, 20); if (miss) { __sync_synchronize(); g.more = 1; sceKernelSignalSema(s_gunSema, 1); } else { sceGxmFinish(C); if (!gunDress(g)) g.state = 4; } } } // another look
    Gun *old = nullptr; for (int gi = 0; gi < s_guns; ++gi) { Gun &g = s_gun[gi]; if (g.state == 3 && g.parts && !strcmp(g.name, name))
        {
            if (g.more == 2) { sceGxmFinish(C); g.more = 0; if (!gunDress(g)) g.state = 4; } if (g.more == 3) { sceGxmFinish(C); free(g.small); free(g.mat); free(g.tex); g.small = nullptr; g.mat = nullptr; g.tex = nullptr; g.more = 0; memcpy(g.hide, hide, 20); g.look = s_wear; __sync_synchronize(); g.state = 1; sceKernelSignalSema(s_gunSema, 1); return -1; } // another weapon with the same body, and its attachments find no room: from the start
            if (!g.more && memcmp(g.hide, hide, 20)) { bool miss = false; gunPics(g, hide, [&](int t) { miss |= g.at[t] < 0; }); memcpy(g.hide, hide, 20); if (miss) { __sync_synchronize(); g.more = 1; sceKernelSignalSema(s_gunSema, 1); } }
        }
        if (g.state && !strcmp(g.name, name)) { g.used = s_frame; if (g.state == 2) { *g_gfxError = 0; g.state = gunReady(g) ? 3 : 4; if (g.state == 4) printf("VITA no gun %s: %s\n", name, g_gfxError), gunTrouble(name, g_gfxError); } return g.state == 3 ? GUN_ID + (int)(&g - s_gun) : -1; } if (g.state != 1 && (!old || !g.state || (old->state && g.used < old->used))) old = &g; }
    if (!old || (old->state && old->used + 4 > s_frame)) return -1; Gun &g = *old; if (g.state) { sceGxmFinish(C); free(g.small); free(g.mat); free(g.tex); g.small = nullptr; g.mat = nullptr; g.tex = nullptr; } snprintf(g.name, sizeof g.name, "%s", name); g.used = s_frame; g.more = 0; memcpy(g.hide, hide, 20); g.look = s_wear; __sync_synchronize(); g.state = 1; sceKernelSignalSema(s_gunSema, 1); return -1;
}
void gfxScale(int shape, float m[3][4]) { const GpShape &sh = shape >= GUN_ID ? s_gun[shape - GUN_ID].set.sh[0] : s_map.sh[shape]; for (int r = 0; r < 3; ++r) { m[r][3] += dot3(m[r], sh.org); for (int k = 0; k < 3; ++k) m[r][k] *= sh.scale; } }
static void guns(const GfxModel *M, int n) // in front of everything: a small part of the depth for itself, and a near edge of its own
{
    static bool shine = true; if (shine != g_gfxSet.shine) { shine = g_gfxSet.shine; for (Gun &g : s_gun) if (g.state == 3 && !gunDress(g)) printf("VITA switch: %s\n", g_gfxError); }
    if (!n) return; if (s_envs) s_env = envAt(M[0].light); static float vp[16]; memcpy(vp, s_vp, sizeof vp); const float near = 0.5f; vp[11] += 2 * (4 - near); s_nowVp = vp; S.own = nullptr; S.uv = -1; sceGxmSetViewport(C, s_rtW / 2.0f, s_rtW / 2.0f, s_rtH / 2.0f, -s_rtH / 2.0f, 0.01f, 0.01f); s_lates = 0; const Own *first = nullptr;
    for (int i = 0; i < n; ++i) { const int k = M[i].shape - GUN_ID; if (k < 0 || k >= s_guns || s_gun[k].state != 3) continue; put(s_gun[k].set, M[i], 0, 0, first); if (!first && s_owns) first = &s_own[s_owns - 1]; }
    for (int so = 10; so < 80; ++so) for (int k = 0; k < s_lates; ++k) if (s_late[k].sort == so) movedPart(s_own[s_late[k].inst & 0x7FFF], s_late[k].part);
    sceGxmSetViewport(C, s_rtW / 2.0f, s_rtW / 2.0f, s_rtH / 2.0f, -s_rtH / 2.0f, 0.5f, 0.5f); s_nowVp = s_vp; S.own = nullptr; S.uv = -1;
}
bool gfxSeen(const float *lo, const float *hi) { return V && around(lo, hi, false); }
const char *gfxShapeName(int s) { return s_small && s >= 0 && s < count(GP_SHAPE) ? names(s_sh[s].name) : "?"; }
int gfxShape(const char *n) { int last = -1; for (int i = 0; s_small && i < count(GP_SHAPE); ++i) if (!strcmp(names(s_sh[i].name), n)) { last = i; if (s_sh[i].moves || s_sh[i].bones == 1) return i; } return last; }
int gfxBones(int shape) { if (shape >= GUN_ID) { const Set &t = s_gun[shape - GUN_ID].set; return t.sh[0].moves ? t.sh[0].bones : 1; } return s_small && shape >= 0 && s_sh[shape].moves ? s_sh[shape].bones : 1; }
const float (*gfxBase(int shape))[8] { if (shape >= GUN_ID) { const Set &t = s_gun[shape - GUN_ID].set; return t.sh[0].moves ? (const float(*)[8])(t.base + t.sh[0].base) : nullptr; } return s_small && shape >= 0 && s_sh[shape].moves ? (const float(*)[8])(s_base + s_sh[shape].base) : nullptr; }
