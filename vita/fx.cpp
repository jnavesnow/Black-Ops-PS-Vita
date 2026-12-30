// vita/fx.cpp: the game's effects. What they do is the original's own code (engine/src/EffectsCore); here: its memory, a thread of its own (core 2) that moves them on and works out their triangles for
// each picture while the picture's thread draws walls and zombies, where the bones are that they hang on, and the renderer's calls they make, which go to gfxfx.h.
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <cgame_mp/cg_local_mp.h>
#include <cgame/cg_local.h>
#include <cgame/cg_effects_load_obj.h>
#include <EffectsCore/fx_system.h>
#include <EffectsCore/fx_update.h>
#include <EffectsCore/fx_draw.h>
#include <EffectsCore/fx_marks.h>
#include <EffectsCore/fx_load_obj.h>
#include <gfx_d3d/r_rendercmds.h>
#include <gfx_d3d/r_workercmds_common.h>
#include <gfx_d3d/r_material.h>
#include <gfx_d3d/r_drawsurf.h>
#include <gfx_d3d/r_scene.h>
#include <gfx_d3d/r_dpvs.h>
#include <gfx_d3d/rb_light.h>
#include <gfx_d3d/r_warn.h>
#include <xanim/xmodel.h>
#include <xanim/dobj.h>
#include <xanim/dobj_utils.h>
#include <qcommon/dobj_management.h>
#include <qcommon/threads.h>
#include <sound/snd_public_async.h>
#include <cgame/cg_sound.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include <psp2/kernel/threadmgr.h>
#include <malloc.h>
#include <math.h>
#include "scene.h"
#include "gfx.h"
#include <EffectsCore/fx_archive.h>
#include "fx.h"
#include "fxdraw.h"
bool vita_mp(void);
extern "C" uint64_t vita_now_us(void); extern cg_s *cgArray; extern cgs_t *cgsArray; extern FxSystemContainer *fx_systemPool; extern FxSystemBuffers *fx_systemBufferPool; extern FxMarksSystem *fx_marksSystemPool; const char *vita_hud_words(unsigned int index); const char *vita_args(void);
static SceKernelLwMutexWork s_lock; static bool s_open; static SceUID s_thread = -1, s_go = -1, s_done = -1; static bool s_asked; static GfxView s_view; static float s_part; static const Scene *s_c, *s_p; static FxFrame *s_frame; static bool s_making;
FxStats g_fxStats; volatile uint8_t g_fxBolted[SCENE_IDS];
int vita_fx_thread(void) { return s_thread; } VitaFx::VitaFx() { on = s_open; if (on) sceKernelLockLwMutex(&s_lock, 1, nullptr); }
VitaFx::~VitaFx() { if (on) sceKernelUnlockLwMutex(&s_lock, 1); }

// ---- the renderer's calls ----
static int matOf(const Material *m)
{
    enum { N = 1024 }; static struct { const Material *m; int k; } t[N]; if (!m) return -1; unsigned i = ((uintptr_t)m >> 4) * 2654435761u >> 22; for (int n = 0; n < N && t[i].m; ++n, i = (i + 1) % N) if (t[i].m == m) return t[i].k; if (t[i].m) return -1;
    t[i].k = gfxFxMat(m->info.name); if (t[i].k < 0) printf("VITA effects: not drawn: %s\n", m->info.name); t[i].m = m; return t[i].k;
}
int vita_fx_mat(const Material *m) { return matOf(m); }
extern const dvar_t *fx_marks, *fx_marks_smodels;
void vita_fx_mark(const Material *wall, const Material *model, const float *org, const float *quat, float turn, const unsigned char *c, float radius, int age, int fade) // FX_ImpactMark
{
    if (!fx_marks->current.enabled || fx_marksSystemPool->noMarks || radius < 0.1f || Material_IsForSeeThruBulletHoleDecal(wall)) return; MarkAskIn a; a.mat[0] = matOf(wall); a.mat[1] = fx_marks_smodels->current.enabled ? matOf(model) : -1; if (a.mat[0] < 0 && a.mat[1] < 0) return; memcpy(a.org, org, 12); UnitQuatToAxis(quat, a.axis); RotatePointAroundVector(a.axis[2], a.axis[0], a.axis[1], turn * 57.295776f); Vec3Cross(a.axis[0], a.axis[2], a.axis[1]);
    a.radius = radius; a.c[0] = c[2]; a.c[1] = c[1]; a.c[2] = c[0]; a.c[3] = c[3]; a.age = age; a.fade = fade; gfxMarkAsk(a);
}
int vita_fx_mark_say(void) { printf("VITA marks: %d made, %d came too late, %.2f ms each, at most %.2f\n", g_marksMade, g_marksLate, g_markMs[0], g_markMs[1]); return 0; }
void vita_flame_draw(FxFrame &f, const GfxView &v, float part);
void __cdecl R_BeginCodeMeshVerts() {}
void __cdecl R_EndCodeMeshVerts() {}
char __cdecl R_ReserveCodeMeshVerts(int n, unsigned __int16 *base) { FxFrame &f = *s_frame; if (f.verts + n > FX_VERTS) { ++g_fxStats.lost; return 0; } *base = f.verts; f.verts += n; return 1; }
char __cdecl R_ReserveCodeMeshIndices(int n, r_double_index_t **o) { FxFrame &f = *s_frame; n = (n + 1) & ~1; if (f.indices + n > FX_INDICES) { ++g_fxStats.lost; return 0; } *o = (r_double_index_t *)(f.i + f.indices); f.indices += n; return 1; }
static float s_args[16][4]; char __cdecl R_ReserveCodeMeshArgs(int n, unsigned int *o) { if (n > 16) return 0; *o = 0; return 1; }
float (*__cdecl R_GetCodeMeshArgs(unsigned int))[4] { return s_args; }
GfxPackedVertex *__cdecl R_GetCodeMeshVerts(unsigned __int16 base) { return (GfxPackedVertex *)s_frame->v + base; }
void __cdecl R_AddCodeMeshDrawSurf(Material *m, r_double_index_t *i, unsigned int n, unsigned int, unsigned int, const char *, unsigned int)
{
    if (!s_making) return; FxFrame &f = *s_frame; const int k = matOf(m); if (k < 0 || !n) return; const unsigned first = (uint16_t *)i - f.i;
    if (f.runs) { FxRun &r = f.run[f.runs - 1]; if (r.mat == k && r.first + r.count == first && r.count + n < 65000) { r.count += n; return; } } if (f.runs == FX_RUNS) { ++g_fxStats.lost; return; } f.run[f.runs++] = { (int16_t)k, (uint16_t)n, first };
}
static GfxParticleCloud s_cloud[FX_CLOUDS]; static int16_t s_cloudMat[FX_CLOUDS]; static int s_clouds;
GfxParticleCloud *__cdecl R_AddParticleCloudToScene(Material *m) { const int k = s_making ? matOf(m) : -1; if (k < 0) return nullptr; if (s_clouds == FX_CLOUDS) { ++g_fxStats.lost; return nullptr; } s_cloudMat[s_clouds] = k; return &s_cloud[s_clouds++]; }
static void place(const GfxScaledPlacement &p, float m[3][4]) { float a[3][3]; UnitQuatToAxis(p.base.quat, a); for (int r = 0; r < 3; ++r) { for (int k = 0; k < 3; ++k) m[r][k] = a[k][r] * p.scale; m[r][3] = p.base.origin[r]; } }
// how much of the screen a triangle covers, 1 = all of it (cut off at its edges and just before the eye)
static float cover(const float (*w)[3])
{
    float a[12][3], b[12][3]; int n = 3; for (int i = 0; i < 3; ++i) { float d[3]; for (int k = 0; k < 3; ++k) d[k] = w[i][k] - s_view.eye[k]; a[i][2] = d[0] * s_view.fwd[0] + d[1] * s_view.fwd[1] + d[2] * s_view.fwd[2]; a[i][0] = (d[0] * s_view.left[0] + d[1] * s_view.left[1] + d[2] * s_view.left[2]) / s_view.tanX; a[i][1] = (d[0] * s_view.up[0] + d[1] * s_view.up[1] + d[2] * s_view.up[2]) / s_view.tanY; }
    for (int side = 0; side < 5 && n; ++side) { auto in = [&](const float *p) { return side == 4 ? p[2] - 4 : p[2] + (side & 1 ? -1 : 1) * p[side >> 1]; }; int m = 0; for (int i = 0; i < n; ++i) { const float *p = a[i], *q = a[(i + 1) % n], x = in(p), y = in(q); if (x >= 0) memcpy(b[m++], p, 12); if ((x >= 0) != (y >= 0)) { const float t = x / (x - y); for (int k = 0; k < 3; ++k) b[m][k] = p[k] + (q[k] - p[k]) * t; ++m; } } n = m; memcpy(a, b, sizeof a); }
    float s = 0; for (int i = 0; i < n; ++i) { const float *p = a[i], *q = a[(i + 1) % n]; s += p[0] / p[2] * q[1] / q[2] - q[0] / q[2] * p[1] / p[2]; } return fabsf(s) / 8;
}
static void area(const FxFrame &f) // now and then, for the log
{
    static int at; if (++at % 30) return; float s = 0; static float bin[9]; static int bins; static const bool say = strstr(vita_args(), "vita_fxbins"); for (int i = 0; i < f.runs; ++i) for (unsigned n = 0; n + 2 < f.run[i].count; n += 3) { float w[3][3]; for (int k = 0; k < 3; ++k) memcpy(w[k], f.v + f.i[f.run[i].first + n + k] * 32, 12); const float c = cover(w); s += c; if (say) { int m = 0; for (int k = 0; k < 3; ++k) { const int a = f.v[f.i[f.run[i].first + n + k] * 32 + 19]; if (a > m) m = a; } int b = 0; while (b < 8 && m >= 1 << b) ++b; bin[b] += c; } } if (say && ++bins == 10) { printf("VITA fx screens by strength (0, 1, 2-3, 4-7, 8-15, 16-31, 32-63, 64-127, 128-255):"); for (float &b : bin) printf(" %.2f", b / bins), b = 0; bins = 0; printf("\n"); } g_fxStats.area += (s - g_fxStats.area) * 0.2f;
}
static void faint(FxFrame &f) // smoke that is nearly gone, or not there yet, shows as little as it costs much: whole screens of it. Each triangle by its strongest corner
{
    if (g_gfxSet.faint) return; for (int i = 0; i < f.runs; ++i) { const FxRun &r = f.run[i]; for (unsigned n = 0; n + 2 < r.count; n += 3) { uint16_t *t = f.i + r.first + n; if (f.v[t[0] * 32 + 19] < 8 && f.v[t[1] * 32 + 19] < 8 && f.v[t[2] * 32 + 19] < 8) t[1] = t[2] = t[0]; } }
}
static void roofs(FxFrame &f) // of materials that are only for the open: each triangle by its first corner
{
    for (int i = 0; i < f.runs; ++i) { const FxRun &r = f.run[i]; const float high[3] = { 0, 0, -1e9f }; if (!gfxFxRoofed(r.mat, (const float *)(f.v + f.i[r.first] * 32)) && !gfxFxRoofed(r.mat, high)) continue; for (unsigned n = 0; n + 2 < r.count; n += 3) { uint16_t *t = f.i + r.first + n; float p[3]; memcpy(p, f.v + t[0] * 32, 12); if (gfxFxRoofed(r.mat, p)) t[1] = t[2] = t[0]; } }
}
static void clouds(FxFrame &f) // R_SetParticleCloudConstants: across a particle on the screen, or drawn out along the way it flies
{
    for (int i = 0; i < s_clouds; ++i)
    {
        const GfxParticleCloud &c = s_cloud[i]; if (!c.count || c.count + c.offset > 1024 || gfxFxRoofed(s_cloudMat[i], c.placement.base.origin)) continue; FxCloud &o = f.cloud[f.clouds++]; o.mat = s_cloudMat[i]; o.first = c.offset; o.count = c.count; o.gauss = c.gaussian; place(c.placement, o.m); const uint8_t *q = (const uint8_t *)&c.color; o.colour[0] = q[2] / 255.0f; o.colour[1] = q[1] / 255.0f; o.colour[2] = q[0] / 255.0f; o.colour[3] = q[3] / 255.0f;
        o.axis[0][0] = c.radius[0]; o.axis[0][1] = o.axis[1][0] = 0; o.axis[1][1] = c.radius[1]; float d[3]; for (int k = 0; k < 3; ++k) d[k] = c.endpos[k] - c.placement.base.origin[k]; const float len = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (c.radius[0] == c.radius[1] || len < 0.001f) continue;
        float x = 0, y = 0; for (int k = 0; k < 3; ++k) x -= d[k] / len * c.radius[1] * s_view.left[k], y += d[k] / len * c.radius[1] * s_view.up[k]; if (x < 0.001f && y < 0.001f) continue; const float l = sqrtf(x * x + y * y), w = c.radius[0] / l, h = w > 1 ? w : 1; o.axis[0][0] = y * w; o.axis[0][1] = -x * w; o.axis[1][0] = x * h; o.axis[1][1] = y * h;
    }
}
void __cdecl R_FilterXModelIntoScene(const XModel *model, const GfxScaledPlacement *p, unsigned __int16, unsigned __int16 *, float)
{
    if (!s_making || !model) return; FxFrame &f = *s_frame; static struct { const XModel *m; int shape; } t[64]; static int n; int k = 0; while (k < n && t[k].m != model) ++k; if (k == n) { if (n == 64) return; t[n++] = { model, gfxShape(model->name) }; if (t[k].shape < 0) printf("VITA effects: no picture of %s\n", model->name); }
    if (t[k].shape < 0) return; if (f.models == FX_MODELS) { ++g_fxStats.lost; return; } FxModel &o = f.model[f.models++]; o.shape = t[k].shape; place(*p, o.m);
}
static float linear(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
void __cdecl R_AddOmniLightToScene(const float *p, const float (*)[3], int radius, float r, float g, float b) // r_scene.cpp: no farther than 200 (r_dlightMaxFullScreenRadius), two in one place are one; gfxflash.h
{
    if (!s_making || radius <= 0) return; FxFrame &f = *s_frame; const float R = radius > 200 ? 200 : radius, c[3] = { linear(r), linear(g), linear(b) }; for (int i = 0; i < f.lights; ++i) { FxLight &l = f.light[i]; float d = 0; for (int k = 0; k < 3; ++k) d += (p[k] - l.p[k]) * (p[k] - l.p[k]); if (fabsf(R - l.r) >= 10 || d >= 100) continue; for (int k = 0; k < 3; ++k) l.p[k] = (l.p[k] + p[k]) / 2, l.c[k] += c[k]; if (R > l.r) l.r = R; return; }
    if (f.lights == FX_LIGHTS) return; FxLight &l = f.light[f.lights++]; memcpy(l.p, p, 12); l.r = R; memcpy(l.c, c, 12);
}
void __cdecl R_AddSpotLightToScene(const float *, const float (*)[3], float, float, float, float) {}
void __cdecl R_GetAverageLightingAtPoint(const float *p, float *o) { gfxFxLight(p, o); static const bool say = strstr(vita_args(), "vita_fxlist"); if (say) printf("VITA fx light at %.0f %.0f %.0f: %.3f %.3f %.3f\n", p[0], p[1], p[2], o[0], o[1], o[2]); }

// ---- the bones ----
static bool scenePlace(const Scene &s, int ent, const float *&org, const float *&q, bool &flips) { if (s.of[ent] >= 0) { const SceneThing &t = s.thing[s.of[ent]]; org = t.org; q = t.q; flips = t.flips; return true; } for (int i = 0; i < s.bolts; ++i) if (s.bolt[i].ent == ent) { org = s.bolt[i].org; q = s.bolt[i].q; flips = s.bolt[i].flips; return true; } return false; }
static void turn(const float *q, const float *t, float m[3][4]) { const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], s = n > 0 ? 2 / n : 0, x = q[0] * s, y = q[1] * s, z = q[2] * s, xx = q[0] * x, yy = q[1] * y, zz = q[2] * z, xy = q[0] * y, xz = q[0] * z, yz = q[1] * z, wx = q[3] * x, wy = q[3] * y, wz = q[3] * z; m[0][0] = 1 - yy - zz; m[0][1] = xy - wz; m[0][2] = xz + wy; m[1][0] = xy + wz; m[1][1] = 1 - xx - zz; m[1][2] = yz - wx; m[2][0] = xz - wy; m[2][1] = yz + wx; m[2][2] = 1 - xx - yy; for (int r = 0; r < 3; ++r) m[r][3] = t[r]; }
static void times(const float a[3][4], const float b[3][4], float o[3][4]) { for (int r = 0; r < 3; ++r) { for (int k = 0; k < 4; ++k) o[r][k] = a[r][0] * b[0][k] + a[r][1] * b[1][k] + a[r][2] * b[2][k]; o[r][3] += a[r][3]; } }
static void between(const float *qa, const float *ta, const float *qb, const float *tb, float f, float m[3][4]) { float q[4], t[3]; const float g = 1 - f, h = qa[0] * qb[0] + qa[1] * qb[1] + qa[2] * qb[2] + qa[3] * qb[3] < 0 ? -f : f; for (int k = 0; k < 4; ++k) q[k] = qa[k] * g + qb[k] * h; for (int k = 0; k < 3; ++k) t[k] = ta[k] + (tb[k] - ta[k]) * f; turn(q, t, m); }
static bool close(const float *a, const float *b) { float d = 0; for (int k = 0; k < 3; ++k) d += (a[k] - b[k]) * (a[k] - b[k]); return d < 128 * 128; }
static bool gunBone(const Scene &c, const Scene &p, float f, const float eye[3][4], int bone, float o[3][4]) // as show.cpp has the gun
{
    const SceneGun &a = p.gun_, &b = c.gun_; if (!b.models) return false; const bool mix = a.models == b.models && a.turn == b.turn; const SceneGun &w = mix ? a : b; float e[3][4], h[3][4], m[3][4]; between(w.q, w.org, b.q, b.org, f, e); times(eye, e, h); if (bone < 0) { memcpy(o, h, 48); return true; }
    int many = 0; for (int i = 0; i < b.models; ++i) many += b.model[i].bones; if (bone >= many) return false; const SceneBone &y = c.bone[b.model[0].bone + bone], &x = mix ? p.bone[a.model[0].bone + bone] : y; between(x.q, x.t, y.q, y.t, f, m); times(h, m, o); return true;
}
bool vita_fx_bone(unsigned int thing, int bone, orientation_t *o) // FX_GetBoneOrientation: for the thread of the effects between the last two steps, for the engine's as it is now
{
    if (bone == 511) bone = -1; const SceUID who = sceKernelGetThreadId(); const bool mine = who == s_thread, engine = who == g_engineThread && !g_killCam.on; float m[3][4]; cg_s *C = cgArray;
    if (thing == 1536)
    {
        if (mine) { float eye[3][4]; for (int k = 0; k < 3; ++k) eye[k][0] = s_view.fwd[k], eye[k][1] = s_view.left[k], eye[k][2] = s_view.up[k], eye[k][3] = s_view.eye[k]; if (!gunBone(*s_c, *s_p, s_part, eye, bone, m)) return false; }
        else // a shot: as the picture (show.cpp) will have eye and gun at that moment of the step
        {
            const Scene &c = g_scene[g_scenes % SCENES], &p = g_scenes ? g_scene[(g_scenes - 1) % SCENES] : c; const float f = c.time > p.time ? fmaxf(0, fminf(1, (C->time - p.time) / (float)(c.time - p.time))) : 1; float a[3], x[3][3], eye[3][4]; for (int k = 0; k < 3; ++k) { float d = c.angles[k] - p.angles[k]; if (d > 180) d -= 360; if (d < -180) d += 360; a[k] = p.angles[k] + d * f; } if (g_view.own) a[0] = g_view.pitch, a[1] = g_view.yaw;
            for (int k = 0; k < 3; ++k) a[k] += p.sway[k] + (c.sway[k] - p.sway[k]) * f; AnglesToAxis(a, x); const float side = p.bob[1] + (c.bob[1] - p.bob[1]) * f; const bool mix = c.flips == p.flips && close(c.eye, p.eye); for (int k = 0; k < 3; ++k) { for (int r = 0; r < 3; ++r) eye[k][r] = x[r][k]; eye[k][3] = (mix ? p.eye[k] + (c.eye[k] - p.eye[k]) * f : c.eye[k]) - x[1][k] * side; } eye[2][3] += p.bob[0] + (c.bob[0] - p.bob[0]) * f;
            if (!gunBone(c, p, f, eye, bone, m)) return false;
        }
    }
    else if (thing >= 1024) { if (thing >= 1536 || !cg_fakeEntitiesInuseArray[thing - 1024]) return false; const cpose_t &q = cg_fakeEntitiesArray[thing - 1024].cent.pose; AnglesToAxis(q.angles, o->axis); for (int k = 0; k < 3; ++k) o->origin[k] = q.origin[k]; return true; }
    else
    {
        const centity_s &e = cg_entitiesArray[0][thing]; if (!e.nextValid || ((e.nextState.lerp.eFlags & 2) && (e.nextState.lerp.eFlags & 0x20))) return false; g_fxBolted[thing] = 40;
        if (engine) { gentity_s *g = &g_entities[thing]; if (!g->r.inuse) return false; const DObj *d = bone >= 0 ? Com_GetServerDObj(thing) : nullptr; if (d && bone < d->numBones) { float w[4][3]; G_DObjGetWorldBoneIndexMatrix(g, bone, w); memcpy(o->axis, w, 36); memcpy(o->origin, w[3], 12); return true; } AnglesToAxis(g->r.currentAngles, o->axis); for (int k = 0; k < 3; ++k) o->origin[k] = g->r.currentOrigin[k]; return true; }
        const Scene &c = mine ? *s_c : g_scene[(who == g_engineThread ? g_scenes : g_scenes - 1) % SCENES], &p = mine ? *s_p : c; /* the sound's thread (automatic guns) must not work out poses while the engine does; a killcam's are of another time */ const float part = mine ? s_part : 1; const float *oa, *ob, *qa, *qb; bool fa, fb; if (!scenePlace(c, thing, ob, qb, fb)) { AnglesToAxis(e.pose.angles, o->axis); for (int k = 0; k < 3; ++k) o->origin[k] = e.pose.origin[k]; return true; } if (!scenePlace(p, thing, oa, qa, fa) || fa != fb || !close(oa, ob)) oa = ob, qa = qb;
        between(qa, oa, qb, ob, part, m); const SceneThing *t = c.of[thing] >= 0 ? &c.thing[c.of[thing]] : nullptr, *u = p.of[thing] >= 0 ? &p.thing[p.of[thing]] : nullptr;
        if (bone >= 0 && t) { if (t->bone0 < 0 || bone >= t->bones) { if (t->animated) for (int k = 0; k < 3; ++k) m[k][3] += t->light[k] - t->org[k]; } /* out of sight: its bones are not worked out */ else { const SceneBone &y = c.bone[t->bone0 + bone], &x = u && u->bone0 >= 0 && u->bones == t->bones && oa != ob ? p.bone[u->bone0 + bone] : y; float b[3][4], w[3][4]; between(x.q, x.t, y.q, y.t, part, b); times(m, b, w); memcpy(m, w, sizeof m); } }
    }
    for (int k = 0; k < 3; ++k) { o->origin[k] = m[k][3]; for (int a = 0; a < 3; ++a) o->axis[a][k] = m[k][a]; } return true;
}
int vita_fx_bone_index(unsigned int thing, unsigned int name, unsigned char *to) { const DObj *o = thing < 1024 ? Com_GetServerDObj(thing) : Com_GetClientDObj(thing, 0); return o ? DObjGetBoneIndex(o, name, to, -1) : 0; }

// ---- sounds that effects make: played by the sound's own thread, which holds what they need ----
static struct { const char *name; float at[3]; } s_sound[16]; static volatile unsigned s_sounds, s_played;
void vita_fx_sound(const char *name, const float *at) { if (s_sounds - s_played >= 16) return; auto &s = s_sound[s_sounds % 16]; s.name = name; memcpy(s.at, at, 12); __sync_synchronize(); ++s_sounds; }
void vita_fx_sounds(void) { while (s_played != s_sounds) { const auto &s = s_sound[s_played % 16]; SND_Play((char *)s.name, 0, 1.0f, CG_SndEntHandle(0, 1022), s.at, 0, 0); ++s_played; } }

// a check (vita_fxlist): every few seconds what is drawn and where on the screen; the picture then stands still for a moment
static volatile bool s_still;
static void list(const FxFrame &f)
{
    static int on = -1; static uint64_t next; if (on < 0) on = strstr(vita_args(), "vita_fxlist") != nullptr; if (!on || vita_now_us() < next) return; next = vita_now_us() + 2600000; s_still = true; FxSystem *S = &FX_GetSystem(0)->system; printf("VITA fx list at %d\n", S->msecNow); static bool named; if (!named) { named = true; for (int i = S->shared->firstActiveEffect; i != S->shared->firstNewEffect; ++i) { const FxEffect *e = &FX_EffectFromHandle(S, S->shared->allEffectHandles[i & 1023])->effect; printf("VITA fx runs %s at %.0f %.0f %.0f\n", e->def->name, e->frameNow.origin[0], e->frameNow.origin[1], e->frameNow.origin[2]); } }
    auto at = [&](const float *p, float *o) { float d[3]; for (int k = 0; k < 3; ++k) d[k] = p[k] - s_view.eye[k]; const float z = d[0] * s_view.fwd[0] + d[1] * s_view.fwd[1] + d[2] * s_view.fwd[2]; o[0] = 480 - 480 * (d[0] * s_view.left[0] + d[1] * s_view.left[1] + d[2] * s_view.left[2]) / z / s_view.tanX; o[1] = 272 - 272 * (d[0] * s_view.up[0] + d[1] * s_view.up[1] + d[2] * s_view.up[2]) / z / s_view.tanY; o[2] = z; };
    for (int i = 0; i < f.runs; ++i) { const FxRun &r = f.run[i]; float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, s[3]; const uint8_t *q = nullptr; for (unsigned n = 0; n < r.count; ++n) { q = f.v + f.i[r.first + n] * 32; float p[3]; memcpy(p, q, 12); at(p, s); if (s[2] < 1) continue; for (int k = 0; k < 3; ++k) lo[k] = fminf(lo[k], s[k]), hi[k] = fmaxf(hi[k], s[k]); } if (hi[0] < 0 || lo[0] > 960 || hi[1] < 0 || lo[1] > 544) continue; printf("VITA fx %s: %d corners, x %.0f-%.0f y %.0f-%.0f far %.0f, colour %02x%02x%02x %02x\n", gfxFxName(r.mat), r.count, lo[0], hi[0], lo[1], hi[1], lo[2], q[18], q[17], q[16], q[19]); }
    for (int i = 0; i < f.clouds; ++i) { const FxCloud &c = f.cloud[i]; const float p[3] = { c.m[0][3], c.m[1][3], c.m[2][3] }; float s[3]; at(p, s); printf("VITA fx cloud %s: %d, x %.0f y %.0f far %.0f\n", gfxFxName(c.mat), c.count, s[0], s[1], s[2]); }
    for (int i = 0; i < f.models; ++i) { const FxModel &c = f.model[i]; const float p[3] = { c.m[0][3], c.m[1][3], c.m[2][3] }; float s[3]; at(p, s); printf("VITA fx model %d: x %.0f y %.0f far %.0f\n", c.shape, s[0], s[1], s[2]); }
}

// a check (vita_fxsheet n): every material once, from number n on, 15 x 8 of them side by side before the eye
static void sheet(FxFrame &f)
{
    static int from = -2; if (from == -2) { const char *a = strstr(vita_args(), "vita_fxsheet "); from = a ? atoi(a + 13) : -1; } if (from < 0) return; f.verts = f.indices = f.runs = f.clouds = f.models = 0; s_clouds = 0; const int many = gfxFxMany(); float n[3]; for (int k = 0; k < 3; ++k) n[k] = -s_view.fwd[k]; const unsigned packed = Vec3PackUnitVec(n).packed;
    for (int i = 0; i < 120 && from + i < many; ++i)
    {
        const float x = -480 + 64 * (i % 15) + 2, y = 272 - 68 * (i / 15) - 2, d = 60; const int v0 = f.verts, i0 = f.indices; for (int c = 0; c < 4; ++c) { const float u = c & 1, w = c >> 1, px = (x + u * 60) / 480 * s_view.tanX * d, py = (y - w * 60) / 272 * s_view.tanY * d; uint8_t *q = f.v + f.verts++ * 32; memset(q, 0, 32); float p[3]; for (int k = 0; k < 3; ++k) p[k] = s_view.eye[k] + s_view.fwd[k] * d - s_view.left[k] * px + s_view.up[k] * py; memcpy(q, p, 12); memset(q + 16, 255, 4); const uint16_t t[2] = { (uint16_t)(u ? 0x3C00 : 0), (uint16_t)(w ? 0x3C00 : 0) }; memcpy(q + 20, t, 4); memcpy(q + 24, &packed, 4); }
        static const uint8_t O[6] = { 0, 1, 2, 2, 1, 3 }; for (uint8_t o : O) f.i[f.indices++] = v0 + o; f.run[f.runs++] = { (int16_t)(from + i), 6, (uint32_t)i0 };
    }
}

// ---- each picture ----
extern int g_vitaTracerTime; void __cdecl CG_InitLocalEntities(int localClientNum); void __cdecl FX_Beam_Begin(); void __cdecl CG_AddLocalEntityTracerBeams(int localClientNum); // the streaks of bullets
static volatile int s_back = -1; // a checkpoint has come back: the level's clock went backwards, the pictures of before are still under way
void vita_fx_back(int time) { if (!s_open) return; VitaFx guard; FX_RewindTo(0, time); s_back = time; } // CG_... SP: what began before that moment goes on, the rest is gone
static void flashTest(FxFrame &f) // tests: vita_flash "x y z reach red green blue": a light that stays; vita_flashes 1: says which there are
{
    static int say = -1; static float t[7]; if (say < 0) { const char *a = strstr(vita_args(), "vita_flash \""); if (!a || sscanf(a + 12, "%f %f %f %f %f %f %f", t, t + 1, t + 2, t + 3, t + 4, t + 5, t + 6) != 7) t[3] = 0; say = strstr(vita_args(), "vita_flashes") != nullptr; }
    if (t[3] > 0) { s_making = true; R_AddOmniLightToScene(t, nullptr, (int)t[3], t[4], t[5], t[6]); s_making = false; } static int n; if (say && f.lights && ++n % 30 == 1) for (int i = 0; i < f.lights; ++i) { const FxLight &l = f.light[i]; printf("VITA flash %d of %d: at %.0f %.0f %.0f, %.0f far, %.3f %.3f %.3f\n", i + 1, f.lights, l.p[0], l.p[1], l.p[2], l.r, l.c[0], l.c[1], l.c[2]); }
}
static void make(void)
{
    const uint64_t t0 = vita_now_us(); VitaFx guard; const Scene &c = *s_c, &p = *s_p; FxSystem *S = &FX_GetSystem(0)->system; int t = p.time + (int)((c.time - p.time) * s_part); if (s_back >= 0) { if (p.time >= s_back && p.time < s_back + 2000 && c.time < s_back + 2000) s_back = -1; else t = S->msecNow; } if (t < S->msecNow) t = S->msecNow; cg_s *C = cgArray; C->refdef.exposureValue.blackPoint[3] = g_gfxStats.exposure;
    FX_BeginUpdate(0); FX_SetNextUpdateTime(0, t); FxCameraUpdate cu; memcpy(cu.vieworg, s_view.eye, 12); memcpy(cu.viewaxis[0], s_view.fwd, 12); memcpy(cu.viewaxis[1], s_view.left, 12); memcpy(cu.viewaxis[2], s_view.up, 12); cu.tanHalfFovX = s_view.tanX; cu.tanHalfFovY = s_view.tanY; cu.zfar = 0; FX_SetNextUpdateCamera(0, &cu);
    FxCmd cmd; memset(&cmd, 0, sizeof cmd); cmd.system = S; FX_UpdateNonDependent(&cmd); FX_UpdateRemaining(&cmd); FX_EndUpdate(0); const uint64_t t1 = vita_now_us(); s_clouds = 0;
    if (s_frame)
    {
        s_making = true; s_frame->lights = 0; FX_AddNonSpriteDrawSurfs(&cmd); FxGenerateVertsCmd g; memset(&g, 0, sizeof g); FX_FillGenerateVertsCmd(0, &g); memcpy(g.vieworg, cu.vieworg, 12); memcpy(g.viewaxis, cu.viewaxis, 36); FX_Beam_Begin(); vita_ropes_draw(*s_frame, s_view, s_part, c, p); vita_flame_draw(*s_frame, s_view, s_part); g_vitaTracerTime = t; memcpy(C->refdef.vieworg, s_view.eye, 12); C->refdef.tanHalfFovX = s_view.tanX; C->refdef.tanHalfFovY = s_view.tanY; CG_AddLocalEntityTracerBeams(0); FX_GenerateVerts(&g); s_making = false; flashTest(*s_frame); sheet(*s_frame); faint(*s_frame); roofs(*s_frame); gfxFxHide(s_frame); area(*s_frame); clouds(*s_frame); list(*s_frame); gfxFxSend(s_frame);
        g_fxStats.verts = s_frame->verts; g_fxStats.runs = s_frame->runs; g_fxStats.clouds = s_frame->clouds; g_fxStats.models = s_frame->models;
    }
    const uint64_t t2 = vita_now_us(); FxStats &q = g_fxStats; q.effects = S->shared->firstNewEffect - S->shared->firstActiveEffect; q.elems = S->shared->activeElemCount; const float a = (t1 - t0) / 1000.0f, b = (t2 - t1) / 1000.0f; q.update += (a - q.update) * 0.05f; q.make += (b - q.make) * 0.05f; if (a + b > q.worst) q.worst = a + b; if (q.elems > q.most) q.most = q.elems;
}
static int work(SceSize, void *) { void vita_engine_thread_fx(void); vita_engine_thread_fx(); for (;;) { sceKernelWaitSema(s_go, 1, nullptr); make(); const int now = fx_systemPool->system.msecNow; sceKernelSignalSema(s_done, 1); gfxMarks(now); } return 0; }
volatile int g_fxShot; void vita_fx_hold(void) // before the picture's thread looks for the scene: the engine goes on
{
    if (!s_open) return; if (s_still) { s_still = false; sceKernelDelayThread(1300000); } static int ms = -2; if (ms == -2) { const char *a = strstr(vita_args(), "vita_hold "); ms = a ? atoi(a + 10) : -1; } if (ms < 0 || !g_fxShot || FX_GetSystem(0)->system.msecNow < g_fxShot + ms) return; g_fxShot = 0; sceKernelDelayThread(1500000); }
// The picture never waits long for the effects: what is not ready is drawn a picture later, from where they were (they are in the level's own places, so that shows as little as an effect that moves at 30 a second)
static FxFrame *s_ready;
static void done(void) { s_asked = false; if (s_frame) s_ready = s_frame; }
void vita_fx_start(const GfxView &v, float part, const Scene &c, const Scene &p)
{
    if (!s_open) return; if (s_asked) { if (sceKernelPollSema(s_done, 1) < 0) return; done(); } static int off; const bool draw = g_gfxSet.effects; if (!draw) { s_ready = nullptr; if (++off % 6) return; } // switched off: they go on unseen, so that they are where they belong when switched on
    gfxFxRooms(); s_view = v; s_part = part; s_c = &c; s_p = &p; s_frame = draw ? gfxFxFrame(s_ready) : nullptr; if (draw && !s_frame) return; s_asked = true; sceKernelSignalSema(s_go, 1);
}
FxFrame *vita_fx_take(void)
{
    static int hurry; /* they were late: the next pictures do not wait at all */ if (s_asked) { SceUInt32 most = 1000; if (hurry ? sceKernelPollSema(s_done, 1) >= 0 : sceKernelWaitSema(s_done, 1, &most) >= 0) done(); else ++g_fxStats.late, hurry = hurry ? hurry : 60; if (hurry) --hurry; } return g_gfxSet.effects ? s_ready : nullptr;
}

// ---- the beginning: the engine's thread, with the client's lock ----
static void names(int from, int to) { cgs_t *g = cgsArray; for (int i = from; i < to; ++i) if (!g->fxs[i]) { const char *n = vita_hud_words(i + 2080); if (n && *n) g->fxs[i] = FX_Register((char *)n); } }
static void media(void) // CG_RegisterGraphics, with the names the zombies' own program has; the events (a bullet, a knife) read the fields four further on
{
    auto &m = cgMedia; auto r = [](const char *n) { return FX_Register(n); }; if (vita_mp()) m.infraredHeartbeat = r("weapon/ir_scope/fx_ir_scope_heartbeat"); if (com_spCampaign) { static const char *const W[] = { "impacts/fx_water_hit_sm", "impacts/fx_water_hit_md", "impacts/fx_water_hit_lg", "impacts/fx_water_object_ripple" }; for (int i = 0; i < 4; ++i) m.physicsWaterEffects[i] = r(W[i]); m.physicsWaterEffects[7] = r("bio/player/fx_player_water_splash_impact"); } /* what floats: engine/src/physics/phys_main.cpp */ m.fxNoBloodFleshHit = m.fxDogNoBlood = r("impacts/fx_flesh_hit_noblood"); m.fxKnifeBlood = m.fxNonFatalHero = r("impacts/fx_flesh_hit_knife"); m.fxKnifeNoBlood = m.fxBodyArmorSmall = r("impacts/fx_flesh_hit_knife_noblood");
}
bool vita_fx_open(void)
{
    if (s_open || strstr(vita_args(), "vita_nofx")) return s_open; if (!gfxFxThere()) return false;
    const unsigned a = sizeof(FxSystemContainer), b = sizeof(FxSystemBuffers), c = 155688; uint8_t *m = (uint8_t *)memalign(128, a + b + c + 384); if (!m) { printf("VITA effects: no memory\n"); return false; } memset(m, 0, a + b + c + 384); fx_systemPool = (FxSystemContainer *)m; m += (a + 127) & ~127u; fx_systemBufferPool = (FxSystemBuffers *)m; m += (b + 127) & ~127u; fx_marksSystemPool = (FxMarksSystem *)m;
    fx_maxLocalClients = 1; fx_systemPool->system.shared = &fx_systemPool->shared; fx_marksSystemPool->frameCount = 1; FX_InitSystem(0); fx_systemPool->system.msecNow = g_scene && g_scenes ? g_scene[(g_scenes - 1) % SCENES].time : 0;
    CG_InitLocalEntities(0); sceKernelCreateLwMutex(&s_lock, "effects", 2, 0, nullptr); s_go = sceKernelCreateSema("effects go", 0, 0, 1, nullptr); s_done = sceKernelCreateSema("effects done", 0, 0, 1, nullptr); s_thread = sceKernelCreateThread("effects", work, 0x10000100 - 5, 128 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (s_thread < 0) { printf("VITA effects: no thread %08x\n", s_thread); return false; }
    names(1, 196); media(); int n = 0; for (int i = 1; i < 196; ++i) n += cgsArray->fxs[i] != nullptr; printf("VITA effects: on, %u KB, %d of the map's\n", (a + b + c) / 1024, n); sceKernelStartThread(s_thread, 0, nullptr); s_open = true; return true;
}
void vita_fx_step(void) { if (!s_open) return; static int at = 1; names(at, at + 16 > 196 ? 196 : at + 16); at = at + 16 >= 196 ? 1 : at + 16; } // what scripts load later
int vita_fx_mark_say(void); void vita_fx_say(void) { if (!s_open) return; if (g_marksMade || g_marksLate) vita_fx_mark_say(); FxStats &q = g_fxStats; printf("VITA effects: %d with %d pieces (most %d), %d points in %d runs over %.1f screens, %d clouds, %d models; %.2f ms to move + %.2f to draw (worst %.1f), the picture waits %.2f, %d times it was not ready; %d did not fit\n", q.effects, q.elems, q.most, q.verts, q.runs, q.area, q.clouds, q.models, q.update, q.make, q.worst, g_gfxStats.fxWait, q.late, q.lost); q.late = 0; q.worst = 0; q.most = 0; q.lost = 0; }
