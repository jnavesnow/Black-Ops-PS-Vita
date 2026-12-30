// vita/rope.cpp: the ropes of the campaign (SP 0x00668700 and beside it): the engine's own rope physics (physics/rope.cpp) three times a step, their ends on the level's own figures, and a band towards the eye for the picture,
// in the material the map has for its ropes (baked as "$rope").
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <physics/rope.h>
#include <qcommon/common.h>
#include <server_mp/server_mp.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include <qcommon/dobj_management.h>
#include "platform.h"
#include "scene.h"
#include "gfx.h"
#include "fxdraw.h"
extern rope_t *g_ropes; extern int g_ropeCount, g_max_ropes; const char *vita_args(void);
// SP 0x00668700: a word "# what rope ..." from the level's scripts
void vita_rope_word(const char *w)
{
    if (!g_ropes) { Rope_Reset(); printf("VITA ropes: room for %d\n", g_max_ropes); } char t[160]; snprintf(t, sizeof t, "%s", w); for (char *c = t; *c; ++c) if (*c == ',') *c = ' '; float a[13] = {}; int n = 0; for (char *c = t + 1, *e; n < 13; c = e, ++n) { a[n] = strtof(c, &e); if (e == c) break; }
    const int what = (int)a[0], r = (int)a[1]; if (n < 2 || !Rope_IsValid(r)) { printf("VITA ropes: no rope %d for %d\n", r, what); return; } if (what != 0x4e && !g_ropes[r].m_in_use) return; auto part = [&](float f) { const int m = g_ropes[r].m_num_particles - 1; const int k = (int)nearbyintf(m * f); return k < 0 ? 0 : k > m ? m : k; };
    switch (what)
    {
    case 0x4e: // length, start, end; what hangs on it, its joint
    {
        const float *from = a + 3; float to[3] = { a[6], a[7], a[8] }; const int ent = (int)a[9], bone = (int)a[10]; const bool on = ent != ENTITYNUM_NONE; float m[4][3]; if (on && vita_rope_end(ent, bone, m, m[3])) { float w[3]; for (int k = 0; k < 3; ++k) w[k] = to[0] * m[0][k] + to[1] * m[1][k] + to[2] * m[2][k] + m[3][k]; memcpy(to, w, 12); }
        Rope_Create(r, from, to, a[2], on ? 0.9f : 1.0f, 1.0f, 1.0f, 0); Rope_AddAnchor(r, 0, from, -1, -1, ROPE_WORLD_CONSTRAINT); const int last = Rope_GetNumParticles(r) - 1; if (on) Rope_AddAnchor(r, last, a + 6, ent, bone, ROPE_CENTITY_CONSTRAINT), g_ropes[r].m_health = (int)a[11]; else Rope_AddAnchor(r, last, to, -1, -1, ROPE_WORLD_CONSTRAINT);
        static int said; if (said++ < 12) printf("VITA ropes: %d, %.0f long, from %.0f %.0f %.0f to %.0f %.0f %.0f, on %d\n", r, a[2], from[0], from[1], from[2], to[0], to[1], to[2], on ? ent : -1); return;
    }
    case 0x50: { rope_t &o = g_ropes[r]; for (int i = o.m_num_constraints - 1; i >= 0; --i) if (o.m_constraints[i].type == ROPE_CENTITY_CONSTRAINT && o.m_constraints[i].pi1 == o.m_constraints[i].pi2) { Rope_RemoveAnchor(r, o.m_constraints[i].pi1); break; } return; } // what hung on it is let go
    case 0x51: Rope_Reset(r); return;
    case 0x52: Rope_SetFlag(r, 1, (int)a[2]); return;
    case 0x53: Rope_SetFlag(r, (int)a[2], (int)a[3]); return;
    case 0x54: if ((int)a[2] == 1) g_ropes[r].m_width = a[3]; return;
    case 0x55: if ((int)a[3] == -1) Rope_AddAnchor(r, part((int)a[2]), a + 4, -1, -1, ROPE_WORLD_CONSTRAINT); else Rope_AddEntAnchor(r, part((int)a[2]), a + 4, (int)a[3], 0); return;
    case 0x56: Rope_RemoveAnchor(r, part((int)a[2])); return;
    case 0x57: { rope_t &o = g_ropes[r]; const int p = part((int)a[2]); for (int i = 0; i < o.m_num_constraints; ++i) { constraint_t &c = o.m_constraints[i]; if (c.pi1 == p && c.pi2 == p) memcpy(c.p, a + 3, 12); } Rope_Activate(r); return; }
    }
    printf("VITA ropes: word %d?\n", what);
}
// A joint of a figure, or the figure itself, where the level has it now (rope.cpp asks for it instead of the PC's own figures).
bool vita_rope_end(int ent, int bone, float (*axis)[3], float *org)
{
    if (ent < 0 || ent >= 1022 || !g_entities[ent].r.inuse) return false; const gentity_s *g = &g_entities[ent]; float m[4][3]; if (bone > 0 && Com_GetServerDObj(ent) && G_DObjGetWorldTagMatrix(g, bone, m)) { memcpy(axis, m, 36); memcpy(org, m[3], 12); return true; }
    AnglesToAxis(g->r.currentAngles, axis); memcpy(org, g->r.currentOrigin, 12); return true;
}
static float s_eye[3]; static float farOff(const rope_t &r, const float *p) { const float *a = r.m_particles[0].p, *b = r.m_particles[r.m_num_particles - 1].p; float d[3], v[3], t = 0, l = 0; for (int k = 0; k < 3; ++k) d[k] = b[k] - a[k], v[k] = p[k] - a[k], t += v[k] * d[k], l += d[k] * d[k]; t = l > 0 ? fminf(1, fmaxf(0, t / l)) : 0; float q = 0; for (int k = 0; k < 3; ++k) { const float x = v[k] - t * d[k]; q += x * x; } return q; }
bool vita_rope_near(int r) { return farOff(g_ropes[r], s_eye) < 9e6f; } // in place of the PC's look whether it is on the screen: it stands still beyond 3000 units
void vita_ropes_step(Scene &s) // the engine's thread, after the scene's things
{
    s.ropes = 0; if (!com_spCampaign || !g_ropes || !g_ropeCount) return; const uint64_t t0 = vita_now_us(); memcpy(s_eye, s.eye, 12); float at[SCENE_ROPES];
    for (int i = 0; i < g_ropeCount; ++i)
    {
        rope_t &r = g_ropes[i]; if (!r.m_in_use || !r.m_num_particles || !r.m_num_constraints) continue; const float d = farOff(r, s_eye); if (d < 9e6f) for (int k = 0; k < 3; ++k) Rope_Tick(nullptr, i, 0.017f, false); if (d > 6.4e7f) continue;
        int to = s.ropes; if (to == SCENE_ROPES) { to = 0; for (int k = 1; k < SCENE_ROPES; ++k) if (at[k] > at[to]) to = k; if (at[to] <= d) continue; } else ++s.ropes; at[to] = d; SceneRope &o = s.rope[to]; o.id = i; o.points = r.m_num_particles > SCENE_ROPE ? SCENE_ROPE : r.m_num_particles; o.width = r.m_width; for (int k = 0; k < o.points; ++k) memcpy(o.p[k], r.m_particles[k].p, 12);
    }
    static float most; static int said; const float ms = (vita_now_us() - t0) * 0.001f; if (s.ropes && ms > most + 0.2f && said < 10) ++said, most = ms, printf("VITA ropes: %d in sight, %.2f ms\n", s.ropes, ms);
}
// Into a checkpoint and out of it: what was hung up is in no other place (the scripts told it once).
extern int g_totalRopeCount, g_ropesWithEntsAnchorsCount, g_ropesWithEntsAnchors[10]; extern bool g_spRestoring;
void vita_ropes_side(void (*io)(void *, int, int))
{
    if (g_spRestoring && g_ropes) for (int i = 0; i < g_ropeCount; ++i) Rope_Reset(i); int n = 0; if (!g_spRestoring && g_ropes) for (int i = 0; i < g_ropeCount; ++i) n += g_ropes[i].m_in_use != 0; io(&n, 4, 0); io(&g_totalRopeCount, 4, 0); if (g_spRestoring) { if (n && !g_ropes) Rope_Reset(); g_ropeCount = g_ropesWithEntsAnchorsCount = 0; }
    for (int i = 0, at = 0; i < n; ++i, ++at)
    {
        if (!g_spRestoring) while (!g_ropes[at].m_in_use) ++at; io(&at, 4, 0); if (at < 0 || at >= g_max_ropes) Com_Error(ERR_DROP, "checkpoint: rope %i", at); rope_t &r = g_ropes[at]; io(&r, offsetof(rope_t, m_client_verts), 0); io(r.m_min, sizeof(rope_t) - offsetof(rope_t, m_min), 0);
        unsigned short joint[30]; for (int k = 0; k < 30; ++k) joint[k] = k < r.m_num_constraints && r.m_constraints[k].type == ROPE_CENTITY_CONSTRAINT ? r.m_constraints[k].bone_name_hash : 0; if (g_spRestoring) memset(joint, 0, sizeof joint); io(joint, sizeof joint, 1); if (!g_spRestoring) continue;
        for (int k = 0; k < r.m_num_constraints; ++k) if (r.m_constraints[k].type == ROPE_CENTITY_CONSTRAINT) r.m_constraints[k].bone_name_hash = joint[k]; r.m_material = nullptr; r.m_client_verts.frame_index = 0; if (at >= g_ropeCount) g_ropeCount = at + 1; if (r.m_num_entity_anchors && g_ropesWithEntsAnchorsCount < 10) g_ropesWithEntsAnchors[g_ropesWithEntsAnchorsCount++] = at;
    }
}
static uint16_t half(float f) { uint32_t b; memcpy(&b, &f, 4); const int e = (int)(b >> 23 & 255) - 112; const uint32_t s = b >> 16 & 0x8000; return e <= 0 ? s : e > 30 ? s | 0x7BFF : s | e << 10 | (b >> 13 & 1023); }
void vita_ropes_draw(FxFrame &f, const GfxView &v, float part, const Scene &c, const Scene &p) // the effects' thread
{
    if (!c.ropes) return; static int mat = -2; if (mat == -2) { mat = gfxFxMat("$rope"); if (mat < 0) printf("VITA ropes: the map has no material for them\n"); } if (mat < 0) return;
    for (int i = 0; i < c.ropes; ++i)
    {
        const SceneRope &r = c.rope[i], *o = nullptr; if (r.points < 2) continue; if (!c.cut) for (int k = 0; k < p.ropes; ++k) if (p.rope[k].id == r.id && p.rope[k].points == r.points) { o = &p.rope[k]; break; }
        float q[SCENE_ROPE][3]; for (int k = 0; k < r.points; ++k) for (int x = 0; x < 3; ++x) q[k][x] = o ? o->p[k][x] + (r.p[k][x] - o->p[k][x]) * part : r.p[k][x];
        // the curve of the PC (a uniform cubic B-spline through these points as its frame), its ends held
        float dist = 0; { float d = 0; for (int x = 0; x < 3; ++x) { const float m = q[r.points / 2][x] - v.eye[x]; d += m * m; } dist = sqrtf(d); } const int fine = dist < 700 ? 3 : dist < 2000 ? 2 : 1, many = (r.points - 1) * fine + 1; if (f.verts + many * 2 > FX_VERTS || f.indices + many * 6 > FX_INDICES || f.runs >= FX_RUNS) return;
        float light[3]; gfxFxLight(q[r.points / 2], light); const int v0 = f.verts, i0 = f.indices; float was[3], along = 0; const float turn = 0.25f / (r.width * 0.5f * 3.1415927f);
        auto at = [&](int j, float *w) { const int k = j / fine; const float t = (float)(j % fine) / fine, a = (1 - t) * (1 - t) * (1 - t) / 6, b = (3 * t * t * t - 6 * t * t + 4) / 6, d = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6, e = t * t * t / 6; auto P = [&](int n, int x) { return n < 0 ? 2 * q[0][x] - q[1][x] : n >= r.points ? 2 * q[r.points - 1][x] - q[r.points - 2][x] : q[n][x]; }; for (int x = 0; x < 3; ++x) w[x] = a * P(k - 1, x) + b * P(k, x) + d * P(k + 1, x) + (e ? e * P(k + 2, x) : 0); };
        for (int j = 0; j < many; ++j)
        {
            float w[3], a[3], b[3], d[3], e[3], s[3]; at(j, w); at(j ? j - 1 : 0, a); at(j < many - 1 ? j + 1 : j, b); float z = 0; for (int x = 0; x < 3; ++x) d[x] = b[x] - a[x], e[x] = v.eye[x] - w[x], z -= e[x] * v.fwd[x]; for (int x = 0; x < 3; ++x) s[x] = d[(x + 1) % 3] * e[(x + 2) % 3] - d[(x + 2) % 3] * e[(x + 1) % 3]; const float l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
            if (j) { float g = 0; for (int x = 0; x < 3; ++x) g += (w[x] - was[x]) * (w[x] - was[x]); along += sqrtf(g) * turn; } memcpy(was, w, 12); const float dot = fmaxf(z, 1) * v.tanX / 480, wide = fmaxf(r.width, dot), strong = r.width / wide, h = l > 0 ? wide * 0.5f / l : 0; // never thinner than a dot of the screen: then fainter
            unsigned col = (unsigned)(255 * fmaxf(strong, 0.35f)) << 24; for (int x = 0; x < 3; ++x) col |= (unsigned)(255 * fminf(1, fmaxf(0, light[x]))) << (8 * (2 - x)); float n[3]; for (int x = 0; x < 3; ++x) n[x] = -v.fwd[x]; static unsigned packed; if (!j) packed = Vec3PackUnitVec(n).packed;
            for (int side = 0; side < 2; ++side) { uint8_t *to = f.v + f.verts++ * 32; memset(to, 0, 32); float y[3]; for (int x = 0; x < 3; ++x) y[x] = w[x] + s[x] * (side ? h : -h); memcpy(to, y, 12); memcpy(to + 16, &col, 4); const uint16_t t[2] = { half(side), half(along) }; memcpy(to + 20, t, 4); memcpy(to + 24, &packed, 4); }
            if (j) { const int k = f.verts - 4; for (int x : { 0, 1, 2, 2, 1, 3 }) f.i[f.indices++] = k + x; }
        }
        f.run[f.runs++] = { (int16_t)mat, (uint16_t)(f.indices - i0), (uint32_t)i0 }; (void)v0;
    }
}
