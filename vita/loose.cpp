// vita/loose.cpp: the map's loose objects (chairs, bottles, crates, fruit: the collision map's "dynents"). At rest they are placed models of the map's pack (bake/bake.cpp, loose()). Whoever hits, stabs or blows one up is told by the engine's own
// client code (DynEntity_client.cpp: its physics, its breaking, its splinters); here is what the picture hears of it: this one is there now, that one is gone. The engine's thread writes into a ring, the picture's thread reads it and slides between two steps.
#include "bo1_web_prelude.h"
#include <DynEntity/DynEntity_client.h>
#include <DynEntity/DynEntity_load_obj.h>
#include <DynEntity/DynEntity_pieces.h>
#include <EffectsCore/fx_draw.h>
#include <cgame_mp/cg_local_mp.h>
#include <game_mp/g_main_mp.h>
#include <physics/phys_main.h>
#include <physics/rope.h>
#include <qcommon/cm_load.h>
#include <win32/win_common.h>
#include <xanim/xmodel.h>
#include "platform.h"
#include "scene.h"
#include "gfx.h"
const char *vita_args(void);
void __cdecl DynEntCl_RegisterDvars(); extern int numPieces; extern BreakablePiece g_breakablePieces[100]; extern const dvar_t *dynEnt_bulletForce; extern rope_t *g_ropes;
enum { RING = 512, SPAWNED = 4096, PIECE = SPAWNED + 256, WALL = PIECE + 100, WALLS = 64, IDS = WALL + WALLS }; enum { ALL, HERE, REST, GONE }; // SPAWNED: what a script or a shot threw into the scene; PIECE: splinters of something broken; WALL: a loose piece of the map's own walls, always told (no placed model stands for it)
struct Say { uint16_t id; uint8_t what; int16_t shape; float q[4], org[3]; }; static Say s_ring[RING]; static volatile unsigned s_said, s_heard;
// ---- the engine's thread ----
struct Alone { Alone() { Sys_EnterCriticalSection(CRITSECT_PHYSICS_UPDATE); Sys_EnterCriticalSection(CRITSECT_PHYSICS); } ~Alone() { Sys_LeaveCriticalSection(CRITSECT_PHYSICS); Sys_LeaveCriticalSection(CRITSECT_PHYSICS_UPDATE); } }; // the effects' thread makes and takes away physics objects too
static uint8_t s_is[IDS]; static bool s_lost, s_open; static int s_last; bool vita_loose_on(void) { return s_open && g_gfxSet.loose; } void vita_loose_anew(void) { s_open = false; } // the level begins anew
static bool say(int id, int what, const float *q, const float *org, const XModel *m, int wall = -1) // false: the picture is behind (it loads something); all of it is told again later
{
    if (s_said - s_heard >= RING) return !(s_lost = true); Say &o = s_ring[s_said % RING]; o.id = id; o.what = what; o.shape = id >= SPAWNED && m ? gfxShape(m->name) : wall; if (q) memcpy(o.q, q, 16), memcpy(o.org, org, 12); __sync_synchronize(); ++s_said; s_is[id] = what; return true;
}
static void open(void)
{
    if (!dynEnt_bulletForce) DynEntCl_RegisterDvars(), DynEntPieces_RegisterDvars(); for (int i = 0; i < numPieces; ++i) if (g_breakablePieces[i].active) Phys_ObjDestroy(0, g_breakablePieces[i].physObjId); numPieces = 0; if (!g_ropes) Rope_Reset();
    const uint64_t t0 = vita_now_us(); DynEntCl_InitEntities(0); int moves = 0; for (int i = 0; i < cm.dynEntCount[0]; ++i) moves += cm.dynEntClientList[0][i].physObjId != 0; memset(s_is, ALL, sizeof s_is); memset(s_is + SPAWNED, GONE, IDS - SPAWNED); s_open = true; s_lost = !say(0, ALL, nullptr, nullptr, nullptr);
    printf("VITA loose objects: %d and %d walls, %d of them hang or turn, %d ms\n", cm.dynEntCount[0], cm.dynEntCount[1], moves, (int)((vita_now_us() - t0) / 1000));
}
void vita_loose_step(void) // each engine step, before the client's own
{
    static const char *const no = strstr(vita_args(), "vita_noloose") /* a check */; if (no || !cm.dynEntClientList[0] || !g_gfxSet.loose) return; if (level.time < s_last) s_open = false; s_last = level.time; Alone alone; if (!s_open) open(); const uint64_t t0 = vita_now_us(); DynEntCl_ProcessEntities(0, level.time);
    if (s_lost && s_said == s_heard) { s_lost = false; uint8_t was[IDS]; memcpy(was, s_is, sizeof was); say(0, ALL, nullptr, nullptr, nullptr); s_is[0] = was[0]; for (int i = 0; i < IDS; ++i) if (was[i] == HERE || was[i] == REST) s_is[i] = HERE; else if (was[i] == GONE && i < SPAWNED) s_is[i] = ALL; } // as if they had just come to where they are
    int moving = 0; const int n = cm.dynEntCount[0], own = cm.originalDynEntCount; for (int i = 0; i < n; ++i)
    {
        const DynEntityClient &c = cm.dynEntClientList[0][i]; const int id = i < own ? i : SPAWNED + i - own; if (id >= PIECE) break; const bool there = c.flags & 1; if (!there) { if (s_is[id] != GONE) say(id, GONE, nullptr, nullptr, nullptr); continue; } if (!c.physObjId && s_is[id] != HERE && !(s_is[id] == GONE)) continue;
        const DynEntityPose &p = cm.dynEntPoseList[0][i]; say(id, c.physObjId ? HERE : REST, p.pose.quat, p.pose.origin, cm.dynEntDefList[0][i].xModel); ++moving;
    }
    for (int i = own; i < n + 1 && i < own + 256; ++i) if (i >= n && s_is[SPAWNED + i - own] != GONE) say(SPAWNED + i - own, GONE, nullptr, nullptr, nullptr);
    for (int i = 0; i < cm.dynEntCount[1] && i < WALLS; ++i)
    {
        const DynEntityClient &c = cm.dynEntClientList[1][i]; const DynEntityPose &p = cm.dynEntPoseList[1][i]; const int id = WALL + i, b = cm.dynEntDefList[1][i].brushModel; if (!(c.flags & 1)) { if (s_is[id] != GONE) say(id, GONE, nullptr, nullptr, nullptr); } else if (c.physObjId || s_is[id] != REST) say(id, c.physObjId ? HERE : REST, p.pose.quat, p.pose.origin, nullptr, gfxBrushDraws(b) ? b : -1), moving += c.physObjId != 0;
    }
    for (int i = 0; i < 100; ++i)
    {
        if (i >= numPieces || !g_breakablePieces[i].active) { if (s_is[PIECE + i] != GONE) say(PIECE + i, GONE, nullptr, nullptr, nullptr); continue; } BreakablePiece &p = g_breakablePieces[i]; if (s_is[PIECE + i] == REST) continue; float at[3], q[4]; Phys_ObjGetInterpolatedState(p.physObjId, at, q); const bool sleeps = Phys_ObjIsAsleep(p.physObjId); say(PIECE + i, sleeps ? REST : HERE, q, at, p.model); ++moving;
    }
    static int most = 7, told; static float worst = 1; const float ms = (vita_now_us() - t0) * 0.001f; if (told < 20 && (moving > most || ms > worst * 1.5f)) ++told, most = moving > most ? moving : most, worst = ms > worst ? ms : worst, printf("VITA loose objects: %d move, %.2f ms\n", moving, ms);
}
// ---- the picture's thread ----
struct Act { uint16_t id; int16_t shape; bool rest, done; uint64_t at; float q0[4], o0[3], q1[4], o1[3], m[3][4]; }; static Act *s_act; static int s_acts; enum { ACTS = 448 };
static void between(const Act &a, float f, float *q, float *o) { float d = 0; for (int k = 0; k < 4; ++k) d += a.q0[k] * a.q1[k]; const float h = d < 0 ? -f : f; for (int k = 0; k < 4; ++k) q[k] = a.q0[k] * (1 - f) + a.q1[k] * h; for (int k = 0; k < 3; ++k) o[k] = a.o0[k] + (a.o1[k] - a.o0[k]) * f; }
static void place(const float *q, const float *o, float m[3][4])
{
    const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], s = n > 0 ? 2 / n : 0, x = q[0] * s, y = q[1] * s, z = q[2] * s, xx = q[0] * x, yy = q[1] * y, zz = q[2] * z, xy = q[0] * y, xz = q[0] * z, yz = q[1] * z, wx = q[3] * x, wy = q[3] * y, wz = q[3] * z;
    m[0][0] = 1 - yy - zz; m[0][1] = xy - wz; m[0][2] = xz + wy; m[1][0] = xy + wz; m[1][1] = 1 - xx - zz; m[1][2] = yz - wx; m[2][0] = xz - wy; m[2][1] = yz + wx; m[2][2] = 1 - xx - yy; for (int k = 0; k < 3; ++k) m[k][3] = o[k];
}
int vita_loose_show(GfxModel *to, int room, GfxBrush *wall, int *walls, int roomW, const float *eye, uint64_t now, float span) // the picture hears what was said; the splinters and what was thrown become models of the picture
{
    if (!s_act && !(s_act = (Act *)calloc(ACTS, sizeof *s_act))) return 0;
    for (unsigned end = s_said; s_heard != end;)
    {
        __sync_synchronize(); const Say &m = s_ring[s_heard % RING]; int k = 0; while (k < s_acts && s_act[k].id != m.id) ++k;
        if (m.what == ALL) gfxLooseBack(), s_acts = 0; else if (m.what == GONE) { if (k < s_acts) s_act[k] = s_act[--s_acts]; gfxLoose(m.id, nullptr, true); }
        else
        {
            const bool fresh = k == s_acts; if (fresh && s_acts == ACTS) { ++s_heard; continue; } if (fresh) ++s_acts; Act &a = s_act[k]; float q[4], o[3]; if (!fresh) between(a, fminf(1, (now - a.at) / (span * 1000)), q, o); a.id = m.id; a.shape = m.shape; memcpy(a.q0, fresh ? m.q : q, 16); memcpy(a.o0, fresh ? m.org : o, 12); memcpy(a.q1, m.q, 16); memcpy(a.o1, m.org, 12); a.at = now; a.rest = m.what == REST; a.done = false;
        }
        __sync_synchronize(); ++s_heard;
    }
    int n = 0; for (int k = 0; k < s_acts; ++k)
    {
        Act &a = s_act[k]; if (!a.done) { const float f = fminf(1, (now - a.at) / (span * 1000)); float q[4], o[3]; between(a, f, q, o); place(q, o, a.m); a.done = f >= 1; if (a.id < SPAWNED) { const bool rest = a.done && a.rest; gfxLoose(a.id, a.m, rest); if (rest) { s_act[k--] = s_act[--s_acts]; continue; } } }
        if (a.id >= WALL) { if (a.shape >= 0 && *walls < roomW) { GfxBrush &w = wall[(*walls)++]; w.model = a.shape; w.vec = nullptr; memcpy(w.m, a.m, 48); } continue; } if (a.id < SPAWNED || a.shape < 0 || n >= room) continue; float d = 0, lo[3], hi[3]; const float r = gfxRadius(a.shape); for (int i = 0; i < 3; ++i) lo[i] = a.m[i][3] - r, hi[i] = a.m[i][3] + r, d += (a.m[i][3] - eye[i]) * (a.m[i][3] - eye[i]); if (d > r * r * 450 * 450 || !gfxSeen(lo, hi)) continue; // farther: not three points wide
        GfxModel &g = to[n++]; memset(&g, 0, sizeof g); g.shape = a.shape; g.owner = SCENE_IDS + SCENE_STILLS + a.id; g.bones = &a.m; g.still = true; for (int i = 0; i < 3; ++i) g.lo[i] = lo[i], g.hi[i] = hi[i], g.light[i] = a.m[i][3];
    }
    return n;
}
