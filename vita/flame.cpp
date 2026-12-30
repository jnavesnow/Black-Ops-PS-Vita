// Flamethrowers. How the burning fuel flies, spreads and dies is the original's own (engine/src/flame); here: when it goes on, and its fires, drops and smoke as triangles for the effects' thread
// (Flame_Generate_Verts). The step has the effects' lock while it moves them.
#include "bo1_web_prelude.h"
#include <cstdio>
#include <cstring>
#include <game_mp/g_main_mp.h>
#include <cgame_mp/cg_local_mp.h>
#include <flame/flame_system.h>
#include <flame/flame_class_fire.h>
#include <flame/flame_class_drips.h>
#include <flame/flame_class_smoke.h>
#include <flame/flame_class_stream.h>
#include <flame/flame_class_chunk.h>
#include <gfx_d3d/r_material.h>
#include <bgame/bg_weapons_def.h>
#include <EffectsCore/fx_beam.h>
#include <cgame/cg_scr_main.h>
#include <EffectsCore/fx_update.h>
#include <cgame/cg_local.h>
#include <universal/com_math.h>
#include "scene.h"
#include "gfx.h"
#include "fx.h"
#include "fxdraw.h"
#include <EffectsCore/fx_system.h>
extern unsigned int cg_centInNextSnapshot[]; extern flameRender_s flameVarList[]; extern int numFlameVars; extern flameSmoke_t *flameSmokeUsed; extern flameStream_s *flameStreamsUsed; int vita_here(const uint16_t **list); static bool s_open, s_burns; const char *vita_args(void); extern "C" uint64_t vita_now_us(void); int vita_fx_mat(const Material *m);
void vita_flame_open(void)
{
    if (s_open) return; for (unsigned i = 1; i < BG_GetNumWeapons(); ++i) if (BG_GetWeaponDef(i)->weapType == WEAPTYPE_GAS) s_open = true; if (!s_open) return; // no flamethrower in this level
    Flame_Init_DVars(); Flame_Init_FlameVars(); Flame_Init();
    if (strstr(vita_args(), "vita_flames")) for (unsigned i = 1; i < BG_GetNumWeapons(); ++i) { const WeaponDef *d = BG_GetWeaponDef(i); if (d->weapType != WEAPTYPE_GAS) continue; for (const flameTable *t : { d->flameTableFirstPersonPtr, d->flameTableThirdPersonPtr }) if (t) { auto n = [](const Material *m) { return m ? m->info.name : "-"; }; auto a = [](const Material *m) { return m ? m->info.textureAtlasColumnCount * 100 + m->info.textureAtlasRowCount : 0; }; printf("VITA flame: columns and rows: fire %d smoke %d drips %d fuel %d %d; start %.0f end %.0f, turn %.0f\n", a(t->fire), a(t->smoke), a(t->drips), a(t->streamFuel), a(t->streamFuel2), t->flameVar_streamChunkStartSize, t->flameVar_streamChunkEndSize, t->flameVar_streamChunkRotationRange); printf("VITA flame: %s %s: fire %s smoke %s drips %s fuel %s %s flame %s %s; fuel long %.0f, flame long %.0f\n", BG_WeaponName(i), t->name, n(t->fire), n(t->smoke), n(t->drips), n(t->streamFuel), n(t->streamFuel2), n(t->streamFlame), n(t->streamFlame2), t->flameVar_streamFuelLength, t->flameVar_streamFlameLength); } }
}
void vita_flame_step(int me, int time) // within the client's step, with the things lent to it
{
    if (!s_open) return; const uint16_t *list; const int n = vita_here(&list); const centity_s *E = cg_entitiesArray[0]; bool fires = false; memset(cg_centInNextSnapshot, 0, MAX_CL_ENTNUM / 8);
    auto look = [&](int i) { const centity_s &c = E[i]; if (c.nextValid && (c.nextState.eType == ET_PLAYER || c.nextState.eType == ET_VEHICLE) && c.nextState.weapon && (c.nextState.eType == ET_VEHICLE || BG_GetWeaponDef(c.nextState.weapon)->weapType == WEAPTYPE_GAS)) cg_centInNextSnapshot[i >> 5] |= 0x80000000u >> (i & 31), fires |= c.nextState.lerp.eFlags & 0x40; }; look(me); for (int i = 0; i < n; ++i) look(list[i]);
    if (!fires && !s_burns) return; VitaFx guard; CG_Flame_Age_All_Objects(time); CG_Flame_Update_Source(0); static const bool say = strstr(vita_args(), "vita_flames"); static int told; if (say && told++ < 30) printf("VITA flame: step at %d: firing %d, streams %d, lists %d, weapon %d flags %x\n", time, fires, flameStreamsUsed != nullptr, numFlameVars, E[me].nextState.weapon, E[me].nextState.lerp.eFlags); s_burns = flameStreamsUsed || flameSmokeUsed || fires; for (int i = 0; i < numFlameVars; ++i) s_burns |= flameVarList[i].fireList || flameVarList[i].dripsList;
}
static uint16_t half(float x) { if (x < 0.0001f) return 0; uint32_t b; memcpy(&b, &x, 4); return (uint16_t)((((b >> 23) & 255) - 112) << 10 | (b >> 13 & 1023)); } // 0 .. 1
static int s_drawn; static unsigned s_packed; /* the way to the eye: packing it takes 30 us */ static void quad(FxFrame &f, const GfxView &v, const Material *m, const flameGeneric_s &g, float back, unsigned colour)
{
    const int k = m ? vita_fx_mat(m) : -1; if (k < 0 || f.verts + 4 > FX_VERTS || f.indices + 6 > FX_INDICES) return; const int life = g.age.endTime - g.age.startTime; const float at = life > 0 ? (g.age.lastUpdateTime - g.age.startTime) / (float)life : 0, a = g.phys.rotation * 0.017453292f, s = sinf(a) * g.size.current, c = cosf(a) * g.size.current;
    const int cols = m->info.textureAtlasColumnCount ? m->info.textureAtlasColumnCount : 1, rows = m->info.textureAtlasRowCount ? m->info.textureAtlasRowCount : 1, many = cols * rows; int frame = (int)(at * many); if (frame >= many) frame = many - 1; if (frame < 0) frame = 0; const float du = 1.0f / cols, dv = 1.0f / rows, u0 = frame % cols * du, v0 = frame / cols * dv;
    float left[3], up[3], p[3]; for (int i = 0; i < 3; ++i) left[i] = v.left[i] * c + v.up[i] * s, up[i] = v.up[i] * c - v.left[i] * s, p[i] = g.phys.origin[i] - g.phys.velocity[i] * back; const int first = f.verts, i0 = f.indices;
    for (int q = 0; q < 4; ++q) { uint8_t *o = f.v + f.verts++ * 32; memset(o, 0, 32); const float l = q & 1 ? -1 : 1, h = q >> 1 ? -1 : 1; float w[3]; for (int i = 0; i < 3; ++i) w[i] = p[i] + left[i] * l + up[i] * h; memcpy(o, w, 12); memcpy(o + 16, &colour, 4); const uint16_t t[2] = { half(u0 + (q & 1) * du), half(v0 + (q >> 1) * dv) }; memcpy(o + 20, t, 4); memcpy(o + 24, &s_packed, 4); }
    static const uint8_t O[6] = { 0, 1, 2, 2, 1, 3 }; for (uint8_t o : O) f.i[f.indices++] = first + o; ++s_drawn; if (f.runs) { FxRun &r = f.run[f.runs - 1]; if (r.mat == k && (int)r.first + r.count == i0 && r.count < 65000) { r.count += 6; return; } } if (f.runs < FX_RUNS) f.run[f.runs++] = { (int16_t)k, 6, (uint32_t)i0 };
}
// Flame_Class_Stream_Render_Item: the unburnt fuel, a band from the muzzle along the first chunks; the curve is worked out here at once (the engine's cCurveManager takes 4 ms for it on the Mac)
static void fuel(const flameStream_s *t)
{
    const flameTable &v = *t->flameVars; const flameSource_t *src = Flame_Source_Get(t->entityNum); if (!v.streamFuel || !v.streamFuel2 || !src || src->currentStream != t || !t->chunkList) return; const cg_s *C = CG_GetLocalClientGlobals(0); const bool third = !CG_IsLocalPlayer(src->entityNum) || ((C->nextSnap->ps.otherFlags & 2) && C->renderingThirdPerson == TP_FOR_MODEL); const int thing = third ? src->thirdDobjHandle : src->firstDobjHandle, bone = third ? src->thirdBoneIndex : src->firstBoneIndex;
    orientation_t o; if (!FX_GetBoneOrientation(0, thing, bone, &o)) return; float p[34][3], d[34]; int n = 0; memcpy(p[0], o.origin, 12); d[0] = 0; n = 1; const float longest = v.flameVar_streamFuelLength * v.flameVar_streamFuelLength, least = thing < 32 ? 14400.0f : 144.0f; float *last = p[0];
    for (const flameChunk_s *c = t->chunkList; c && n < 32; c = (const flameChunk_s *)c->gen.listLocal.next) { const float *q = c->gen.phys.origin; const float far2 = Vec3DistanceSq(o.origin, q); if (Vec3DistanceSq(last, q) <= 1 || !((far2 > least && longest > far2) || (!c->gen.listLocal.next && longest > far2))) continue; int at = n++; while (at > 1 && d[at - 1] > far2) memcpy(p[at], p[at - 1], 12), d[at] = d[at - 1], --at; memcpy(p[at], q, 12); d[at] = far2; last = p[at]; }
    if (n < 2) return; int many = (int)v.flameVar_streamFuelNumSegments; if (many > 128) many = 128; if (many < 2) return; float (*w)[3] = t->renderList->fuelVerts;
    for (int i = 0; i < many; ++i) { const float u = (float)i / many * (n - 1); const int k = (int)u; const float f = u - k, g = 1 - f, b[4] = { g * g * g / 6, (3 * f * f * f - 6 * f * f + 4) / 6, (-3 * f * f * f + 3 * f * f + 3 * f + 1) / 6, f * f * f / 6 }; const float *q[4] = { p[k ? k - 1 : 0], p[k], p[k + 1 < n ? k + 1 : n - 1], p[k + 2 < n ? k + 2 : n - 1] }; for (int a = 0; a < 3; ++a) w[i][a] = b[0] * q[0][a] + b[1] * q[1][a] + b[2] * q[2][a] + b[3] * q[3][a]; } memcpy(w[0], o.origin, 12);
    FxBeam m; memset(&m, 0, sizeof m); memcpy(m.begin, o.origin, 12); memcpy(m.end, p[n - 1], 12); m.beginRadius = v.flameVar_streamFuelSizeStart; m.endRadius = v.flameVar_streamFuelSizeEnd; m.beginColor.packed = m.endColor.packed = -1; m.material = v.streamFuel; m.material2 = v.streamFuel2; m.segmentVerts = w[0]; m.segmentCount = many - 1; m.perpSegmentCount = 1; m.flags = 14; const int loop = (int)(1000 * v.flameVar_streamFuelAnimLoopTime); m.animFrac = loop > 0 ? src->lastUsedTime % loop / (float)loop : 0; FX_Beam_Add(&m);
}
void vita_flame_draw(FxFrame &f, const GfxView &v, float part) // the effects' thread, with their lock
{
    if (!s_open || !s_burns) return; const float back = (1 - part) * 0.05f; s_drawn = 0; static float ms[3]; static int times; const uint64_t t0 = vita_now_us(); for (const flameStream_s *t = flameStreamsUsed; t; t = (const flameStream_s *)t->gen.listGlobal.next) if (t->flameVars->flameVar_streamFuelLength > 0.1f) fuel(t);
    const uint64_t t1 = vita_now_us(); { float n[3]; for (int i = 0; i < 3; ++i) n[i] = -v.fwd[i]; s_packed = Vec3PackUnitVec(n).packed; } for (const flameSmoke_t *s = flameSmokeUsed; s; s = (const flameSmoke_t *)s->gen.listGlobal.next)
    {
        const int life = s->gen.age.endTime - s->gen.age.startTime; const float at = life > 0 ? (s->gen.age.lastUpdateTime - s->gen.age.startTime) / (float)life : 1; float a = 1; if (at < s->smokeFadein) a = at / s->smokeFadein; else if (at > s->smokeFadeout) a = 1 - (at - s->smokeFadeout) / (1 - s->smokeFadeout); a *= s->smokeMaxAlpha; if (a <= 0) continue;
        const unsigned b = (unsigned)(255 * s->smokeBrightness) & 255; quad(f, v, s->material, s->gen, back, b | b << 8 | b << 16 | (unsigned)(fminf(a, 1) * 255) << 24);
    }
    for (int i = 0; i < numFlameVars; ++i)
        for (int k = 0; k < 2; ++k) { const flameGeneric_s *first = k ? flameVarList[i].dripsList : flameVarList[i].fireList; if (!first || !first->stream || !first->listLocal.next) continue; const Material *m = k ? first->stream->flameVars->drips : first->stream->flameVars->fire; const flameGeneric_s *all[400]; int n = 0; for (const flameGeneric_s *g = first; g && n < 400; g = g->listLocal.next) all[n++] = g; while (n) quad(f, v, m, *all[--n], back, ~0u); }
    const uint64_t t2 = vita_now_us(); ms[0] += (t1 - t0) * 0.001f; ms[1] += (t2 - t1) * 0.001f; if (++times == 60) { static const bool say = strstr(vita_args(), "vita_flames"); if (say) printf("VITA flame: %d pictures of it, fuel %.2f ms, fire and smoke %.2f ms\n", s_drawn, ms[0] / times, ms[1] / times); times = 0; ms[0] = ms[1] = 0; }
    static int most; if (s_drawn > most) { most = s_drawn; static const bool say = strstr(vita_args(), "vita_flames"); if (say) printf("VITA flame: %d pictures of it at once\n", most); }
}
