// What the picture shows of the running game: at the end of every engine step the server's own state is copied here (view, doors, models, zombies with their bones).
#include <clientscript/cscr_stringlist.h>
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <game_mp/actor_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server/sv_game.h>
#include <bgame/bg_weapons_def.h>
#include <bgame/bg_weapons.h>
#include <bgame/bg_weapons_ammo.h>
#include <xanim/xmodel.h>
#include <xanim/dobj.h>
#include <xanim/dobj_utils.h>
#include <qcommon/dobj_management.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include <universal/com_pack.h>
#include <clientscript/scr_const.h>
#include <set>
#include <string>
#include <map>
#include <unordered_map>
#include <psp2/kernel/threadmgr.h>
#include "scene.h"
#include "aim.h"
#include "menu.h"
#include "join.h"
#include "cgame.h"
#include "gfx.h"
#include "gfxpack.h"
#include "platform.h"
#include "fx.h"
bool vita_mp(void); double __cdecl Com_GetTimescaleForSnd();
extern XModel *cached_models[512]; extern float g_vitaScale[1024]; // setscale
int g_engineThread; Scene *g_scene; volatile unsigned g_scenes, g_scenesShown; volatile uint8_t g_sceneSeen[SCENE_IDS]; SceneView g_view;
static char s_event[32][16]; static volatile unsigned s_told, s_heard;
#include <game/g_scr_vehicle.h>
void vita_ride_say(const struct NitrousVehicle *); // engine/src/physics/phys_main.cpp
void vita_event(const char *what) { vita_client_event(what); if (s_told - s_heard >= 32) return; snprintf(s_event[s_told % 32], 16, "%s", what); __sync_synchronize(); ++s_told; }
const char *vita_event_next(void) { return s_heard == s_told ? nullptr : s_event[s_heard++ % 32]; }

struct Known { int shape; float r; bool still; }; // still: one bone, or no pose of its own
static const Known &known(const XModel *m)
{
    static std::unordered_map<const XModel *, Known> k; auto i = k.find(m); if (i != k.end()) return i->second;
    Known n; n.shape = gfxShape(m->name); n.r = m->radius > 1 ? m->radius : 16; n.still = m->numBones <= 1; if (n.shape < 0) printf("VITA no picture of %s\n", m->name); return k[m] = n;
}
// The bits of model k's bones, first bone first, out of the whole thing's.
void vita_hidden(const DObj *o, int bone, int *to) { const unsigned *h = o->hidePartBits; const int w = bone >> 5, s = bone & 31; for (int i = 0; i < 5; ++i) { const unsigned a = w + i < 5 ? h[w + i] : 0, b = w + i + 1 < 5 ? h[w + i + 1] : 0; to[i] = s ? a << s | b >> (32 - s) : a; } }
static bool sent(const gentity_s *e) { return e->r.inuse && !(e->r.svFlags & 1) && !(e->s.lerp.eFlags & 0x20) && !(e->r.clientMask[0] >> g_me & 1); }
float g_sceneMs[4]; // what it costs the engine's thread each step: things, hands and gun; and the worst of each
SceneVision g_vision = { -1, -1, 0, 0 };
static void look(const char *name, int ms)
{
    const int k = gfxLook(name); if (k < 0) { printf("VITA picture: no look %s\n", name); return; } if (k == g_vision.to) return; g_vision.from = g_vision.to; g_vision.ms = ms; g_vision.at = vita_now_us(); __sync_synchronize(); g_vision.to = k; printf("VITA picture: look %s in %d ms\n", name, ms);
}
// Who lies on the ground sees the last stand's look, whatever the level's is (CG_SelectVisionSet: pm_type 6 or 7; the server's word 'F' names it).
static char s_level[64], s_last[64] = "laststand"; static int s_lastMs; static int s_over; // whose look lies over the level's: 1 the last stand, 2 an infrared scope, 3 the camera of a guided missile (CG_VisionSetApplyToRefdef)
void vita_vision(const char *name, int ms) { snprintf(s_level, sizeof s_level, "%s", name); if (!s_over) look(name, ms); }
void vita_vision_last(const char *name, int ms) { snprintf(s_last, sizeof s_last, "%s", name); s_lastMs = ms; if (s_over == 1) look(name, ms); }
void vita_look_side(void (*io)(void *, int, int), bool saving) { io(s_level, sizeof s_level, 0); if (!saving) { if (*s_level && !s_over) look(s_level, 0); } } // a checkpoint has the level's look too: a failed mission ends in another
static void over(int pm)
{
    const char *of = nullptr; const int now = pm == 6 || pm == 7 ? 1 : vita_sight(&of); if (now == s_over) return; s_over = now;
    if (now == 1) look(s_last, s_lastMs); else if (now) look(of, 0); else if (*s_level) look(s_level, 0); else g_vision.from = g_vision.to = -1;
}
// A game with others: the loading picture, or the map's film, stays until everybody is in; the level's scripts say so for the program (_load_common.gsc: all_players_are_connected). Nobody can wait for one film's end here, so it ends then.
volatile bool g_vitaWaits; extern "C" void vita_step(const char *what);
static bool waits(void)
{
    static bool in; if (in || (!vita_joined() && (!vita_hosting() || vita_mp()))) return false; const gentity_s &me = g_entities[g_me]; static int from = -1;
    if (vita_mp()) in = vita_join_ready() && me.client;
    else if (!vita_joined()) in = Dvar_GetInt("all_players_are_connected") != 0;
    else if (vita_join_ready() && me.client) { if (from < 0) from = level.time; const int t = me.client->ps.pm_type; in = (t != 4 && t != 5) || level.time > from + 8000; } // who comes in the middle of a round watches the others until the next one
    if (in && g_opening) g_opening = 3; if (!in && !g_vitaWaits) { static char s[96]; snprintf(s, sizeof s, "%s", UI_SafeTranslateString("MP_WAITING_FOR_PLAYERS")); vita_step(s); } g_vitaWaits = !in; return !in;
}
// One of the server's things: a model, a moving wall, a light.
// The plane under a figure nearby, for its shadow (gfxshade.h): a line straight down through the map, again only when it has gone a little.
static void groundOf(const Scene &s, SceneThing &t, float height)
{
    t.ground[2] = 0; if (!t.posed || !g_gfxSet.shades) return; float d = 0; for (int k = 0; k < 3; ++k) d += (t.org[k] - s.eye[k]) * (t.org[k] - s.eye[k]); if (d > 850 * 850) return;
    static struct { float at[3], plane[4]; bool set; } was[SCENE_ENTS]; auto &w = was[t.ent & 1023]; float m = 0; for (int k = 0; k < 3; ++k) m += (t.org[k] - w.at[k]) * (t.org[k] - w.at[k]); if (!w.set || m > 9)
    {
        const float from[3] = { t.org[0], t.org[1], t.org[2] + height }, to[3] = { t.org[0], t.org[1], t.org[2] - 90 }, none[3] = {}; trace_t r = {}; col_context_t ctx; CM_BoxTrace(&r, from, to, none, none, 0x2001, &ctx); w.set = true; memcpy(w.at, t.org, 12); w.plane[2] = 0;
        if (r.fraction < 1 && r.fraction > 0 && r.normal.vec.v[2] > 0.6f) { for (int k = 0; k < 3; ++k) w.plane[k] = r.normal.vec.v[k]; w.plane[3] = 0; for (int k = 0; k < 3; ++k) w.plane[3] -= w.plane[k] * (from[k] + (to[k] - from[k]) * r.fraction); }
    }
    memcpy(t.ground, w.plane, 16);
}
static bool g_mp, s_tick; /* 50 ms have gone by: the engine may make up for several steps at once, and nobody has left the picture then */ static void thing(Scene &s, int i)
{
        gentity_s *e = &g_entities[i]; if (s_tick && g_sceneSeen[i]) --g_sceneSeen[i]; if (g_fxBolted[i]) { --g_fxBolted[i]; if (e->r.inuse && s.bolts < 48) { SceneBolt &b = s.bolt[s.bolts++]; b.ent = i; b.flips = e->s.lerp.eFlags & 2; for (int k = 0; k < 3; ++k) b.org[k] = e->r.currentOrigin[k]; AnglesToQuat(e->r.currentAngles, b.q); } } if (!e->r.inuse) return; const int type = e->s.eType;
        if (type == 10) { if (s.lights < SCENE_LIGHTS) { float c[4]; Byte4UnpackRgba((const unsigned char *)&e->s.lerp.u, c); const float v = e->s.lerp.u.turret.gunAngles[1]; s.light[s.lights++] = { (int)e->s.index.brushmodel, { c[0] * v, c[1] * v, c[2] * v } }; } return; }
        if (!sent(e) || (type == 1 && !(e->client && e->client->sess.sessionState == SESS_STATE_PLAYING))) return;
        if ((type == 6 || type == 0) && e->s.solid == 0xFFFFFF)
        {
            if (!gfxBrushDraws(e->s.index.brushmodel)) return; /* walls only the zombies and the player feel */ if (s.brushes >= SCENE_BRUSHES) { static bool said; if (!said) said = true, printf("VITA picture: more than %d moving walls\n", SCENE_BRUSHES); return; } s.brushOf[i] = s.brushes; SceneBrush &b = s.brush[s.brushes++]; b.ent = i; b.model = e->s.index.brushmodel; b.flips = e->s.lerp.eFlags & 2; b.always = e->s.lerp.eFlags2 & 0x4000000; for (int k = 0; k < 3; ++k) b.org[k] = e->r.currentOrigin[k]; AnglesToQuat(e->r.currentAngles, b.q); return;
        }
        if (type != 1 && type != 2 /* a player's body */ && type != 17 && type != 19 && type != 6 && type != 0 && type != 3 && type != 4 && type != 11 && type != 12 && type != 13 && type != 14 && type != 16 /* helicopter, plane, car, wreck */) return; if (e->s.lerp.eFlags & 0x200 && type == 6) return;
        DObj *o = Com_GetServerDObj(i); if (!o || s.things >= SCENE_MODELS) return; bool any = false; for (int k = 0; k < o->numModels; ++k) any |= known(o->models[k]).shape >= 0; if (!any) return;
        SceneThing &t = s.thing[s.things]; t.ent = i; t.first = s.models; t.count = 0; t.flips = e->s.lerp.eFlags & 2; t.hot = type == 17 || (type == 1 && !(e->client->sess.cs.perks[1] & 8)) /* CG_Player, CG_Actor: whoever is not cold-blooded */; t.size = g_vitaScale[i & 1023] > 0 ? g_vitaScale[i & 1023] : 1; for (int k = 0; k < 3; ++k) t.org[k] = e->r.currentOrigin[k]; AnglesToQuat(e->r.currentAngles, t.q);
        t.animated = o->tree || o->numModels > 1; const bool pose = t.animated && (g_sceneSeen[i] || (g_mp && (type == 1 || type == 2)) /* all of them, for the killcam */) && s.bones + o->numBones <= SCENE_BONES; t.posed = pose || !t.animated; const SceneBone *from = nullptr; int first = 0;
        if (pose) { int all[5] = { -1, -1, -1, -1, -1 }; bgs_t *const was = bgs; bgs = &level_bgs; /* the players' poses ask for it, and between the steps there is none */ G_DObjCalcPose(e, all); bgs = was; from = (const SceneBone *)SV_DObjGetMatrixArray(e); first = s.bones; memcpy(&s.bone[first], from, o->numBones * sizeof *from); s.bones += o->numBones; }
        t.bone0 = pose ? first : -1; t.bones = pose ? o->numBones : 0; float r = 0; int bone = 0; for (int k = 0; k < o->numModels; bone += o->models[k++]->numBones) { const Known &n = known(o->models[k]); if (n.shape < 0 || s.models >= SCENE_MODELS) continue; SceneModel &m = s.model[s.models++]; ++t.count; m.ent = i; m.shape = n.shape; m.bone = pose ? first + bone : -1; vita_hidden(o, bone, m.hide); if (n.r > r) r = n.r; }
        if (from) { for (int a = 0; a < 3; ++a) t.lo[a] = 1e9f, t.hi[a] = -1e9f; for (int b = 0; b < o->numBones; ++b) for (int a = 0; a < 3; ++a) { const float v = from[b].t[a]; if (v < t.lo[a]) t.lo[a] = v; if (v > t.hi[a]) t.hi[a] = v; } r = 0; for (int a = 0; a < 3; ++a) r = fmaxf(r, fmaxf(fabsf(t.lo[a]), fabsf(t.hi[a]))); r += type == 17 || type == 19 || type == 1 || type == 2 ? 12 : 24; } else if (type == 17 || type == 19 || type == 1 || type == 2) r = 96;
        r *= t.size; for (int a = 0; a < 3; ++a) t.lo[a] = -r, t.hi[a] = r; // whichever way it turns
        if (type == 17 || type == 19 || type == 1 || type == 2) t.light[0] = t.org[0], t.light[1] = t.org[1], t.light[2] = t.org[2] + 32; else for (int a = 0; a < 3; ++a) t.light[a] = (e->r.absmin[a] + e->r.absmax[a]) / 2;
        if (type == 17 || type == 19 || type == 1 || type == 2 || (type != 14 && o->numBones >= 60 && t.animated)) groundOf(s, t, 24); else t.ground[2] = 0; // men, dogs, bodies; the campaign's players of a scene are script models
        s.of[i] = s.things++;
}
// A mission: who is tied to a body with a camera joint (tag_camera) sees from there and not from the standing height; PlayerLinkToAbsolute takes the direction from it too. Going there and back the view slides for 0.4 s, and afterwards it looks where it looked last (CG_UpdateCameraMode 0x4eadf0, CG_StartCameraMode 0x44ec90, the eye 0x78a3a0, the slide 0x628ff0 of the campaign's program).
static void tagEye(Scene &s, gentity_s *me)
{
    static bool was, any; static int from = -1, before; static float org[3], ang[3], start[3], turn[3], base[4][3], baseAng[3]; static const gentity_s *on; playerState_s &ps = me->client->ps; s.tag = s.held = false; if (!com_spCampaign) return;
    if (level.time < before || level.time > before + 300) any = false, from = -1; before = level.time; // the start, or a checkpoint
    const gentity_s *b = ps.pm_type == 1 && me->tagInfo ? me->tagInfo->parent : nullptr; float m[4][3]; static const dvar_s *by; if (!by) by = Dvar_FindVar("cg_cameraUseTagCamera");
    const bool use = b && (!by || by->current.enabled) && b->r.inuse && !(b->r.svFlags & 1) && !(b->r.clientMask[0] >> g_me & 1) /* hidden or not: some scenes have a body only for the camera */ && Com_GetServerDObj(b->s.number) && G_DObjGetWorldTagMatrix(b, scr_const.tag_camera, m);
    if (any && use != was) { float a[3] = { ang[0], ang[1], 0 }; SetClientViewAngle(me, a); memcpy(s.angles, ps.viewangles, 12); from = level.time; memcpy(start, org, 12); memcpy(turn, ang, 12); on = b; if (b) AnglesToAxis(b->r.currentAngles, base), memcpy(base[3], b->r.currentOrigin, 12), memcpy(baseAng, b->r.currentAngles, 12); printf("VITA eye: %s%s\n", use ? "on the camera joint of " : "back on the player's own height", use ? SL_ConvertToString(G_ModelName(b->model), SCRIPTINSTANCE_SERVER) : ""); }
    was = use; any = true; if (use) { s.tag = true; memcpy(s.eye, m[3], 12); if (ps.pm_flags & 0x4000000) s.held = true, AxisToAngles(m, s.angles); }
    if (from >= 0 && level.time - from < 400)
    {
        if (on && on == b) { float now[3][3], d[3], v[3]; AnglesToAxis(b->r.currentAngles, now); for (int k = 0; k < 3; ++k) d[k] = start[k] - base[3][k]; for (int k = 0; k < 3; ++k) v[k] = Vec3Dot(d, base[k]); for (int k = 0; k < 3; ++k) start[k] = b->r.currentOrigin[k] + v[0] * now[0][k] + v[1] * now[1][k] + v[2] * now[2][k], turn[k] += AngleNormalize180(b->r.currentAngles[k] - baseAng[k]), base[3][k] = b->r.currentOrigin[k], baseAng[k] = b->r.currentAngles[k]; memcpy(base, now, sizeof now); } // it starts from a place that moves along
        const float f = (level.time - from) / 400.0f, e = 0.5f * (1 + sinf(3.14159265f * f - 1.57079633f)); for (int k = 0; k < 3; ++k) s.eye[k] = start[k] + (s.eye[k] - start[k]) * e, s.angles[k] = turn[k] + AngleNormalize180(s.angles[k] - turn[k]) * f; s.held = true;
    }
    memcpy(org, s.eye, 12); memcpy(ang, s.angles, 12);
}
void vita_scene_step(void)
{
    if (!g_scene || waits() || (vita_joined() && !vita_join_ready())) return; const gentity_s *me = &g_entities[g_me]; if (!me->client) return; const uint64_t t0 = vita_now_us(); if (vita_hosting()) vita_host_step(); over(me->client->ps.pm_type);
    Scene &s = g_scene[g_scenes % SCENES]; s.things = s.models = s.bones = s.brushes = s.lights = s.bolts = 0; memset(s.of, -1, sizeof s.of); memset(s.brushOf, -1, sizeof s.brushOf); s.time = level.time; s.infrared = s_over == 2;
    const playerState_s &ps = me->client->ps; for (int k = 0; k < 3; ++k) s.eye[k] = ps.origin[k], s.angles[k] = ps.viewangles[k]; s.eye[2] += ps.viewHeightCurrent; s.flips = ps.eFlags & 2; s.alive = me->health > 0; s.tied = vita_tied(ps); tagEye(s, &g_entities[g_me]);
    { // CG_GetViewFov: the sight's zoom
        s.ads = ps.fWeaponPosFrac; float wide = 65; if (g_menuLevel || com_spCampaign) { static const dvar_s *f; if (!f) f = Dvar_FindVar("cg_fov"); if (f) wide = f->current.value; } s.fov = wide; const int w = BG_GetViewmodelWeaponIndex(&ps); s.weapon = w; s.clip = w ? BG_GetAmmoInClip(&ps, w) : 0; s.stock = w ? BG_GetTotalAmmoReserve(&ps, w) : 0; const WeaponVariantDef *v = w ? BG_GetWeaponVariantDef(w) : nullptr; snprintf(s.gun, sizeof s.gun, "%s", v && v->szInternalName ? v->szInternalName : "");
        static float last; const bool in = s.ads >= last; last = s.ads; if (v && s.ads > 0 && BG_IsAimDownSightWeapon(w)) { const float to = v->fAdsZoomFov1 > 1 && v->fAdsZoomFov1 < wide ? v->fAdsZoomFov1 : wide, f = in ? v->fAdsZoomInFrac : v->fAdsZoomOutFrac; float z = s.ads >= 1 ? 1 : f > 0 ? (s.ads - (1 - f)) / f : 0; if (z > 0) s.fov = wide - (wide - to) * z; }
    }
    g_engineThread = sceKernelGetThreadId(); s.cut = false; s.span = 50 / fmaxf(0.05f, Com_GetTimescaleForSnd()); g_mp = vita_mp();
    { static uint64_t last; static unsigned shown; s_tick = t0 - last > 45000 && g_scenesShown != shown /* a picture has been made since: a hitch lets nobody vanish */; if (s_tick) last = t0, shown = g_scenesShown; }
    vita_above(s, ps); // Dead Ops Arcade: from above, and the player is seen
    vita_mission_light(s); // a mission's own fog and sun
    s.blur = vita_blur(); vita_filters(s.filter, s.eye);
    const int mark[2] = { (s.above && !s.watch) || g_ownBody ? -1 : g_me, s.watch && !s.above && ps.clientNum != g_me ? ps.clientNum : -1 }; // whose eyes it is, and who is out: not seen, but remembered
    for (int i = 0; i < level.num_entities && i < SCENE_ENTS; ++i) if (i != mark[0] && i != mark[1]) thing(s, i);
    { extern const char *vita_args(void); static const bool say = strstr(vita_args(), "vita_body"); static int next; if (say && level.time >= next && me->tagInfo && me->tagInfo->parent) // +set vita_body 1: where the joints of what the player hangs on are, seen from the eye (forward, left, up)
    {
        next = level.time + 1000; const gentity_s *e = me->tagInfo->parent; if (Com_GetServerDObj(e->s.number)) { float ax[3][3]; AnglesToAxis(ps.viewangles, ax); printf("VITA body %s, eye %.1f high, angles %.0f %.0f %.0f:", SL_ConvertToString(G_ModelName(e->model), SCRIPTINSTANCE_SERVER), ps.viewHeightCurrent, ps.viewangles[0], ps.viewangles[1], ps.viewangles[2]); if (static const XModel *was; const XModel *m = G_GetModel(e->model)) if (m != was) { was = m; for (int i = 0; i < m->numBones; ++i) printf("\nVITA base %d %s: q %.3f %.3f %.3f %.3f t %.2f %.2f %.2f", i, SL_ConvertToString(m->boneNames[i], SCRIPTINSTANCE_SERVER), m->baseMat[i].quat[0], m->baseMat[i].quat[1], m->baseMat[i].quat[2], m->baseMat[i].quat[3], m->baseMat[i].trans[0], m->baseMat[i].trans[1], m->baseMat[i].trans[2]); printf("\nVITA body again:"); }
            for (const char *t : { "tag_player", "tag_view", "tag_camera", "tag_torso", "j_spine4", "j_neck", "j_head", "j_wrist_ri", "j_wrist_le" }) { float p[3]; const unsigned n = SL_FindLowercaseString(t, SCRIPTINSTANCE_SERVER); if (!n || !G_DObjGetWorldTagPos(e, n, p)) continue; float d[3] = { p[0] - s.eye[0], p[1] - s.eye[1], p[2] - s.eye[2] }; printf(" %s %.1f %.1f %.1f", t, Vec3Dot(d, ax[0]), Vec3Dot(d, ax[1]), Vec3Dot(d, ax[2])); }
            for (const char *t : { "tag_view", "j_spine4" }) { float w[4][3]; const unsigned n = SL_FindLowercaseString(t, SCRIPTINSTANCE_SERVER); if (n && G_DObjGetWorldTagMatrix(e, n, w)) { printf(" axes of %s", t); for (int i = 0; i < 3; ++i) printf(" (%.2f %.2f %.2f)", Vec3Dot(w[i], ax[0]), Vec3Dot(w[i], ax[1]), Vec3Dot(w[i], ax[2])); } } printf(" at %d\n", level.time); }
    } }
    { extern const char *vita_args(void); static const bool say = strstr(vita_args(), "vita_people"); static int next; if (say && level.time >= next) { next = level.time + 1000; for (int i = 0; i < level.num_entities && i < SCENE_ENTS; ++i) { const gentity_s *e = &g_entities[i]; if (!e->r.inuse || !e->actor) continue; const int n = s.of[i]; const SceneThing *t = n >= 0 ? &s.thing[n] : nullptr; float head[3] = {}; if (Com_GetServerDObj(i)) G_DObjGetWorldTagPos(e, scr_const.j_head, head);
        printf("VITA person %d %.1f: at %.0f %.0f %.0f head %.0f %.0f %.0f flags %x sv %x mask %x %s %s seen %d r %.0f\n", i, level.time * 0.001f, e->r.currentOrigin[0], e->r.currentOrigin[1], e->r.currentOrigin[2], head[0], head[1], head[2], e->s.lerp.eFlags, e->r.svFlags, e->r.clientMask[0], t ? "there" : "not there", t && t->posed ? "posed" : "", g_sceneSeen[i], t ? t->hi[0] : 0);
        if (const DObj *o = Com_GetServerDObj(i)) if (t && t->bone0 >= 0) { int b = 0; char line[400]; int len = 0; for (int k = 0; k < o->numModels && len < 300; ++k) for (int j = 0; j < o->models[k]->numBones && len < 300; ++j, ++b) { const char *name = SL_ConvertToString(o->models[k]->boneNames[j], SCRIPTINSTANCE_SERVER); if (strstr(name, "jaw") || strstr(name, "lid") || strstr(name, "brow")) { const SceneBone &x = s.bone[t->bone0 + b], *h = nullptr; int c = 0; for (int kk = 0; kk < o->numModels && !h; ++kk) for (int jj = 0; jj < o->models[kk]->numBones; ++jj, ++c) if (!strcmp(SL_ConvertToString(o->models[kk]->boneNames[jj], SCRIPTINSTANCE_SERVER), "j_head")) { h = &s.bone[t->bone0 + c]; break; } if (h) len += snprintf(line + len, sizeof line - len, " %s %.3f", name, fabsf(x.q[0] * h->q[0] + x.q[1] * h->q[1] + x.q[2] * h->q[2] + x.q[3] * h->q[3])); } } if (len) printf("VITA face %d:%s\n", i, line); } } } }
    { extern const char *vita_args(void); static const bool say = strstr(vita_args(), "vita_ride"); static int next; if (say && level.time >= next) if (const gclient_s *cl = g_entities[g_me].client) { next = level.time + 1000; int chain[8], links = 0; for (const gentity_s *e = &g_entities[g_me]; e && links < 5; e = e->tagInfo ? e->tagInfo->parent : nullptr) chain[links++] = e->s.number; if (g_entities[g_me].r.ownerNum.isDefined()) chain[links++] = g_entities[g_me].r.ownerNum.entnum(); for (int at = 0; at < links; ++at) { const int v = chain[at]; const gentity_s *e = &g_entities[v]; const DObj *o = Com_GetServerDObj(v); const int n = s.of[v]; const SceneThing *t = n >= 0 ? &s.thing[n] : nullptr; // +set vita_ride 1: what the player rides in
        printf("VITA ride %d type %d flags %x %x sv %x mask %x at %.0f %.0f %.0f angles %.0f %.0f %.0f, eye %.0f %.0f %.0f, %s %d models %s, %s%s seen %d r %.0f lock %d owner %d speed %.0f\n", v, e->s.eType, e->s.lerp.eFlags, e->s.lerp.eFlags2, e->r.svFlags, e->r.clientMask[0], e->r.currentOrigin[0], e->r.currentOrigin[1], e->r.currentOrigin[2], e->r.currentAngles[0], e->r.currentAngles[1], e->r.currentAngles[2], s.eye[0], s.eye[1], s.eye[2], o && o->models[0] ? o->models[0]->name : "-", o ? o->numModels : 0, o && o->numModels > 1 ? o->models[1]->name : "", t ? "there" : "not there", t && t->posed ? " posed" : "", g_sceneSeen[v], t ? t->hi[0] : 0, cl->ps.viewlocked, cl->ps.viewlocked_entNum, sqrtf(e->s.lerp.pos.trDelta[0] * e->s.lerp.pos.trDelta[0] + e->s.lerp.pos.trDelta[1] * e->s.lerp.pos.trDelta[1])); if (e->scr_vehicle) { extern int vita_rideOf; if (e->scr_vehicle->nitrousVehicle) vita_ride_say(e->scr_vehicle->nitrousVehicle); else vita_rideOf = v; } if (e->scr_vehicle && level.time > 12000) { static bool put; const char *w = put ? nullptr : strstr(vita_args(), "vita_boat "); float b[4]; if (w && sscanf(w + 10, "\"%f %f %f %f", &b[0], &b[1], &b[2], &b[3]) == 4) { put = true; float turn[3] = { 0, b[3], 0 }; VEH_Teleport((gentity_s *)e, b, turn, 0); printf("VITA vehicle put at %.0f %.0f %.0f\n", b[0], b[1], b[2]); } } } } }
    if (g_mp)
    {
        const int things = s.things, models = s.models, bones = s.bones; for (const int i : mark) if (i >= 0) thing(s, i); reelStep(s); s.things = things; s.models = models; s.bones = bones; for (const int i : mark) if (i >= 0) s.of[i] = -1;
        static bool was; const bool past = ps.deltaTime != 0; s.cut = past != was; was = past; if (past && !vita_joined() /* what comes from the host is the past already */ && reelShow(s, level.time - ps.deltaTime, g_killCam.own ? -1 : ps.clientNum)) s.bolts = 0;
    }
    vita_client_step(s); const uint64_t t1 = vita_now_us(); vita_gun_step(s); const uint64_t t2 = vita_now_us(); vita_hud_step(s.hud, s.fov, s.above ? s.eye : nullptr, s.angles); vita_ropes_step(s);
    { void vita_campaign_step(void); vita_campaign_step(); } bool vita_campaign_resuming(void); static int there; if (there < 3) there = vita_campaign_resuming() ? 0 : g_menuLevel || level.time > 5000 ? 3 : g_entities[g_me].client && g_entities[g_me].client->sess.sessionState == SESS_STATE_PLAYING ? there + 1 : 0; // the first steps show a spectator until the scripts let the player in: no picture yet, the film stays
    { // the boards of a window, as long as they all hang there: one wall
        const GpBunch *B = nullptr; const int n = gfxBunches(&B); if (n) { static int16_t where[4096]; memset(where, -1, sizeof where); for (int i = 0; i < s.brushes; ++i) if (s.brush[i].model < 4096) where[s.brush[i].model] = i; bool gone = false;
            for (int j = 0; j < n; ++j) { const GpBunch &g = B[j]; bool all = true; for (int k = 0; k < g.count && all; ++k) { const int w = g.member[k] < 4096 ? where[g.member[k]] : -1; if (w < 0) { all = false; break; } const SceneBrush &b = s.brush[w]; all = fabsf(b.org[0] - g.org[k][0]) + fabsf(b.org[1] - g.org[k][1]) + fabsf(b.org[2] - g.org[k][2]) < 0.05f && fabsf(b.q[0]) + fabsf(b.q[1]) + fabsf(b.q[2]) < 1e-3f && !b.flips; } if (!all) continue;
                for (int k = 0; k < g.count; ++k) { SceneBrush &b = s.brush[where[g.member[k]]]; if (k) b.model = 0, gone = true; else b.model = g.brush, b.org[0] = b.org[1] = b.org[2] = 0; } }
            if (gone) { int to = 0; for (int i = 0; i < s.brushes; ++i) { if (!s.brush[i].model) { s.brushOf[s.brush[i].ent] = -1; continue; } if (to != i) s.brush[to] = s.brush[i]; s.brushOf[s.brush[to].ent] = to; ++to; } s.brushes = to; } } }
    { static int most = 0; if (s.brushes > most + 15) most = s.brushes, printf("VITA picture: %d moving walls, %d things of %d models, %d lights\n", s.brushes, s.things, s.models, s.lights); }
    if (there == 3 && g_opening == 1) vita_film_hold(); { static bool first = true; void vita_level_first(void); if (there == 3 && first) first = false, vita_level_first(); } vita_cgame_step(); if (g_killCam.own) { memcpy(s.eye, g_killCam.org, 12); memcpy(s.angles, g_killCam.ang, 12); s.fov = g_killCam.fov; s.above = true; s.exposure = 0; s.sun[3] = 0; } vita_aim_step(ps, s.fov); s.at = vita_now_us(); const float ms[2] = { (t1 - t0) / 1000.0f, (t2 - t1) / 1000.0f }; for (int k = 0; k < 2; ++k) { g_sceneMs[k] += (ms[k] - g_sceneMs[k]) * 0.02f; if (ms[k] > g_sceneMs[k + 2]) g_sceneMs[k + 2] = ms[k]; } __sync_synchronize(); if (there == 3) ++g_scenes;
}
// A menu stands over the level: the same picture again, with the menu on it.
void vita_paused_step(void)
{
    if (!g_scene || !g_scenes) return; Scene &s = g_scene[g_scenes % SCENES]; memcpy(&s, &g_scene[(g_scenes - 1) % SCENES], sizeof s); vita_hud_step(s.hud, s.fov, s.above ? s.eye : nullptr, s.angles); s.at = vita_now_us(); __sync_synchronize(); ++g_scenes;
}
// the lists for the baker (tools/models.sh)
void vita_scene_dump()
{
    static std::set<std::string> known; static int next; static std::map<std::string, int> kinds; if (level.time < next) return; next = level.time + 2000;
    auto say = [&](const char *why, const XModel *m) { if (m && m->name && known.insert(m->name).second) printf("VITA model %s %s bones %d lods %d\n", why, m->name, m->numBones, m->numLods); };
    for (int i = 0; i < 512; ++i) say("registered", cached_models[i]);
    static bool hides; if (!hides) { hides = true; std::set<std::string> h; for (unsigned i = 1; i < BG_GetNumWeapons(); ++i) { const WeaponVariantDef *v = BG_GetWeaponVariantDef(i); const WeaponDef *d = BG_GetWeaponDef(i); if (!v || !d || !v->szInternalName || !*v->szInternalName) continue; if (d->inventoryType == WEAPINVENTORY_ALTMODE && !d->bUseOnlyAltWeaoponHideTagsInAltMode) continue; /* these hide what the gun they belong to hides */
        for (int k = 0; k < 32; ++k) for (const XModel *m : { d->worldModel && k < 16 ? d->worldModel[k] : nullptr, d->gunXModel && k >= 16 ? d->gunXModel[k - 16] : nullptr }) if (m && m->boneNames) { unsigned b[5] = {}; for (int t = 0; t < 32 && v->hideTags && v->hideTags[t]; ++t) for (int n = 0; n < m->numBones; ++n) if (m->boneNames[n] == v->hideTags[t]) b[n >> 5] |= 0x80000000u >> (n & 31); char l[200]; snprintf(l, sizeof l, "VITA hide %s %08x %08x %08x %08x %08x", m->name, b[0], b[1], b[2], b[3], b[4]); if (h.insert(l).second) puts(l); } } }
    static bool guns; if (!guns) { guns = true; for (unsigned i = 0; i < BG_GetNumWeapons(); ++i) { const WeaponDef *d = BG_GetWeaponDef(i); if (!d) continue; if (d->gunXModel) for (int k = 0; k < 16; ++k) if (d->gunXModel[k]) printf("VITA gun %s %s\n", d->szOverlayName ? d->szOverlayName : "?", d->gunXModel[k]->name); if (d->handXModel) printf("VITA hands %s\n", d->handXModel->name); if (d->worldModel) for (int k = 0; k < 16; ++k) say("weapon", d->worldModel[k]); } }
    for (int i = 0; i < level.num_entities; ++i)
    {
        const gentity_s *e = &g_entities[i]; if (!e->r.inuse) continue; const DObj *o = Com_GetServerDObj(i); char t[160]; snprintf(t, sizeof t, "type %d%s%s%s%s", e->s.eType, e->r.svFlags & 1 ? " unsent" : "", e->s.lerp.eFlags & 0x20 ? " nodraw" : "", e->s.solid == 0xFFFFFF ? " brush" : "", o ? o->numModels > 1 ? " models" : " model" : "");
        if (!kinds[t]++) printf("VITA entity %s: first %d at %.0f %.0f %.0f %s\n", t, i, e->r.currentOrigin[0], e->r.currentOrigin[1], e->r.currentOrigin[2], o && o->models[0] ? o->models[0]->name : ""); if (o) for (int k = 0; k < o->numModels; ++k) say(e->s.eType == 17 ? "actor" : "entity", o->models[k]);
    }
    static int n; if (++n % 10 == 0) { for (auto &k : kinds) printf("VITA entities %s: %d a look\n", k.first.c_str(), k.second / n); }
}
