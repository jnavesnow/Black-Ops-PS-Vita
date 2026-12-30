// Target assist and the knife's lunge, as the console game does them (engine/src/aim_assist: AimTarget_UpdateClientTargets, AimAssist_CalcSlowdown, _ApplyLockOn, _ApplyAutoMelee) with its own numbers.
// The engine's step finds who may be aimed at; the picture's thread turns the view with it, once a picture.
#include "bo1_web_prelude.h"
#include <cstdio>
#include <cstring>
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server/sv_game.h>
#include <bgame/bg_misc.h>
#include <bgame/bg_weapons.h>
#include <bgame/bg_weapons_ammo.h>
#include <bgame/bg_weapons_def.h>
#include <cgame_mp/cg_local_mp.h>
#include <EffectsCore/fx_system.h>
#include <clientscript/scr_const.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include "scene.h"
#include "aim.h"
#include "join.h"
bool vita_mp(void); int vita_here(const uint16_t **list); bool g_aimOn = true;
enum { MOST = 6 }; static const float SLOW_W = 90, KNIFE_W = 320, KNIFE_H = 240, RADIUS = 10, DOG = 20;
struct Target { int ent; float org[3], axis[3][3], lo[3], hi[3], vel[3], aim[3], d2; };
struct Aim { int n; bool slow, lock; float range[2], vel[3]; Target t[MOST]; }; static Aim s_aim[2]; static volatile int s_now; static volatile int s_locked = 1023; static float s_fov = 65; static volatile float s_said = 1; // s_locked: the picture's thread alone
static struct { volatile bool on; volatile float pitch, yaw; int state, ent; } s_knife; // state: 0 none, 1 has someone, 2 turning to them
// The view: how most apart things are on the screen, -1 .. 1
struct Look { float eye[3], axis[3][3], tx, ty, inv; };
static void lookAt(Look &l, const float *eye, float pitch, float yaw, float fov) { const float a[3] = { pitch, yaw, 0 }; memcpy(l.eye, eye, 12); AnglesToAxis(a, l.axis); l.ty = tanf(fov * 0.00872665f) * 0.75f; l.tx = l.ty * (960.0f / 544); l.inv = 0.47780272f / l.ty; }
static bool box(const Look &l, const Target &t, float *lo, float *hi) // AimAssist_ConvertToClipBounds
{
    lo[0] = lo[1] = 1e9f; hi[0] = hi[1] = -1e9f; float d[3]; for (int k = 0; k < 3; ++k) d[k] = t.org[k] - l.eye[k];
    for (int i = 0; i < 8; ++i) { const float c[3] = { i & 1 ? t.hi[0] : t.lo[0], i & 2 ? t.hi[1] : t.lo[1], i & 4 ? t.hi[2] : t.lo[2] }; float p[3]; for (int k = 0; k < 3; ++k) p[k] = d[k] + c[0] * t.axis[0][k] + c[1] * t.axis[1][k] + c[2] * t.axis[2][k]; const float w = Vec3Dot(p, l.axis[0]); if (w <= 0) continue; const float x = -Vec3Dot(p, l.axis[1]) / (w * l.tx), y = -Vec3Dot(p, l.axis[2]) / (w * l.ty); lo[0] = fminf(lo[0], x); hi[0] = fmaxf(hi[0], x); lo[1] = fminf(lo[1], y); hi[1] = fmaxf(hi[1], y); }
    if (lo[0] >= hi[0] || lo[1] >= hi[1] || lo[0] > 1 || lo[1] > 1 || hi[0] < -1 || hi[1] < -1) return false; for (int k = 0; k < 2; ++k) lo[k] = fmaxf(lo[k], -1), hi[k] = fminf(hi[k], 1); return true;
}
static bool within(const float *lo, const float *hi, float w, float h) { w *= (544 / 480.0f) / 960; h *= (544 / 480.0f) / 544; return w >= lo[0] && hi[0] >= -w && h >= lo[1] && hi[1] >= -h; }
static float middle(const float *lo, const float *hi) { const float x = (lo[0] + hi[0]) * 0.5f, y = (lo[1] + hi[1]) * 0.5f; return x * x + y * y; }
// ---- the step ----
void vita_aim_step(const playerState_s &ps, float fov)
{
    s_fov = fov; const int to = !s_now; Aim &a = s_aim[to]; a.n = 0; a.slow = a.lock = false; const unsigned w = BG_GetViewmodelWeaponIndex(&ps);
    if (w && !(ps.otherFlags & 2) && !(ps.pm_type >= 2 && ps.pm_type <= 5) && ps.pm_type < 9 && !(ps.eFlags & 0x4000))
    {
        const WeaponDef *d = BG_GetWeaponDef(w); const WeaponVariantDef *v = BG_GetWeaponVariantDef(w); a.range[0] = d->aimAssistRange; a.range[1] = v->fAimAssistRangeAds; memcpy(a.vel, ps.velocity, 12);
        const bool guided = d->requireLockonToFire || d->guidedMissileType == MISSILE_GUIDANCE_TVGUIDED, off = ps.weapFlags & 2 && d->impactType != IMPACT_TYPE_BLADE, knifes = ps.weaponstate >= 47 && ps.weaponstate <= 49;
        a.slow = !guided && !knifes && !(ps.pm_flags & 0x10000) && (ps.eFlags & 0x300 || BG_WeaponAmmo(&ps, w) > 0 || ps.throwBackGrenadeTimeLeft > 0); a.lock = !guided && !knifes && !off;
        float eye[3] = { ps.origin[0], ps.origin[1], ps.origin[2] + ps.viewHeightCurrent }; Look l; lookAt(l, eye, ps.viewangles[0], ps.viewangles[1], fov);
        struct { int n; float d; Target t; } c[MOST]; int have = 0; const uint16_t *list; const int all = vita_here(&list); const centity_s *E = cg_entitiesArray[0]; const int team = g_entities[g_me].client->sess.cs.team; const float most = fmaxf(a.range[0], a.range[1]);
        for (int i = 0; i < all; ++i)
        {
            const int n = list[i]; const centity_s &e = E[n]; const entityState_s &s = e.nextState; const int k = s.eType; if (!e.nextValid || (k != ET_PLAYER && k != ET_ACTOR && k != ET_SCRIPTMOVER) || s.lerp.eFlags & 0x20 || s.lerp.eFlags2 & 0x1000000) continue; const gentity_s &g = g_entities[n];
            if (k == ET_PLAYER) { if (s.lerp.eFlags & 0x40000 || !g.client || (g.client->sess.cs.team == team && team)) continue; } else if (k == ET_ACTOR) { if (s.lerp.eFlags & 0x40000 || s.lerp.u.actor.team == team || (!vita_mp() && !(s.lerp.eFlags & 0x800))) continue; } else if (!(s.lerp.eFlags & 0x800)) continue;
            Target t; t.ent = n; memcpy(t.org, e.pose.origin, 12); float d[3]; Vec3Sub(t.org, ps.origin, d); t.d2 = Vec3Dot(d, d); const bool close = t.d2 <= 255 * 255; if (!close && t.d2 > most * most) continue;
            AnglesToAxis(e.pose.angles, t.axis); t.lo[0] = t.lo[1] = -30; t.hi[0] = t.hi[1] = 30; t.lo[2] = 0; t.hi[2] = 80; float lo[2], hi[2]; if (!box(l, t, lo, hi) || !within(lo, hi, close ? KNIFE_W * l.inv : SLOW_W * 4, close ? KNIFE_H * l.inv : SLOW_W * 4)) continue; // somewhere near the middle, roughly
            const float m = middle(lo, hi); int at = have < MOST ? have++ : MOST; while (at > 0 && c[at - 1].d > m) { if (at < MOST) c[at] = c[at - 1]; --at; } if (at < MOST) c[at].n = n, c[at].d = m, c[at].t = t;
        }
        for (int i = 0; i < have; ++i)
        {
            Target t = c[i].t; const gentity_s *g = &g_entities[t.ent]; const centity_s &e = E[t.ent]; const int k = e.nextState.eType; float head[3], top[3];
            if (k == ET_SCRIPTMOVER) { if (!g->r.bmodel) memcpy(t.lo, g->r.mins, 12), memcpy(t.hi, g->r.maxs, 12); if (t.hi[0] <= t.lo[0]) for (int a = 0; a < 3; ++a) t.lo[a] = -1, t.hi[a] = 1; for (int a = 0; a < 3; ++a) head[a] = t.org[a] + (t.lo[a] + t.hi[a]) * 0.5f; }
            else
            {
                if (!G_DObjGetWorldTagPos(g, scr_const.aim_vis_bone, head)) continue; if (!G_DObjGetWorldTagPos(g, scr_const.aim_highest_bone, top)) memcpy(top, head, 12);
                if (k == ET_PLAYER) t.lo[0] = t.lo[1] = -RADIUS, t.hi[0] = t.hi[1] = RADIUS, t.lo[2] = 0, t.hi[2] = top[2] - t.org[2];
                else { const float *f = t.axis[0], *r = t.axis[1]; for (int a = 0; a < 3; ++a) { const float p[4] = { RADIUS * f[a], -(RADIUS + DOG) * f[a], RADIUS * r[a], -RADIUS * r[a] }; t.lo[a] = fminf(fminf(p[0], p[1]), fminf(p[2], p[3])); t.hi[a] = fmaxf(fmaxf(p[0], p[1]), fmaxf(p[2], p[3])); } t.hi[2] += top[2] - t.org[2]; }
            }
            trace_t hit; col_context_t how; G_TraceCapsule(&hit, eye, vec3_origin, vec3_origin, head, ps.clientNum, 0x803003, &how); if (hit.fraction != 1 && Trace_GetEntityHitId(&hit) != t.ent) continue; if (!FX_ClientVisibilityTest(0, eye, head)) continue; // behind something, or behind smoke
            for (int a = 0; a < 3; ++a) t.vel[a] = (e.nextState.lerp.pos.trBase[a] - e.currentState.pos.trBase[a]) * 20, t.aim[a] = t.org[a] + (t.lo[a] + t.hi[a]) * 0.5f; if (Vec3Dot(t.vel, t.vel) > 1500 * 1500) memset(t.vel, 0, 12); /* put somewhere else */ if (k == ET_PLAYER) G_DObjGetWorldTagPos(g, scr_const.aim_bone, t.aim); a.t[a.n++] = t;
        }
    }
    static const bool say = strstr(GetCommandLineA(), "vita_aimsay"); static int told; if (say && a.n && level.time > told + 200) { told = level.time; printf("VITA aim: %d there; first thing %d, %d away, going %.0f %.0f; slow %.2f lock %d view %.1f %.1f; gun state %d, at %.0f %.0f\n", a.n, a.t[0].ent, (int)sqrtf(a.t[0].d2), a.t[0].vel[0], a.t[0].vel[1], s_said, s_locked, ps.viewangles[0], ps.viewangles[1], ps.weaponstate, ps.origin[0], ps.origin[1]); }
    __atomic_store_n(&s_now, to, __ATOMIC_RELEASE);
}
static const Target *best(const Aim &a, const Look &l, float range, float w, float h, int first = 1023)
{
    const Target *b = nullptr; float bd = 1e9f; for (int i = 0; i < a.n; ++i) { const Target &t = a.t[i]; float lo[2], hi[2]; if (t.d2 > range * range || !box(l, t, lo, hi) || !within(lo, hi, w, h)) continue; const float d = t.ent == first ? -1 : middle(lo, hi); if (d < bd) bd = d, b = &t; } return b;
}
void vita_aim_knife(const playerState_s &ps, usercmd_s *cmd) // AimAssist_ApplyAutoMelee
{
    static bool was; const bool now = cmd->button_bits.testBit(2), hit = now && !was; was = now; cmd->meleeChargeDist = 0; cmd->meleeChargeYaw = 0; const unsigned w = BG_GetViewmodelWeaponIndex(&ps); if (!w || ps.eFlags & 0x4300) { s_knife.on = false; s_knife.state = 0; return; } const Aim &a = s_aim[s_now];
    if (s_knife.state != 2 && hit)
    {
        const WeaponDef *d = BG_GetWeaponDef(w); const float range = d->meleeChargeRange ? d->meleeChargeRange : BG_IsBayonetWeapon(w) ? 200 : vita_mp() ? 128 : 90; float eye[3] = { ps.origin[0], ps.origin[1], ps.origin[2] + ps.viewHeightCurrent }; Look l; lookAt(l, eye, ps.viewangles[0], ps.viewangles[1], s_fov);
        const Target *t = best(a, l, range, KNIFE_W * l.inv, KNIFE_H * l.inv); if (!t) { s_knife.state = 0; s_knife.on = false; return; } s_knife.ent = t->ent; s_knife.state = 1;
        if (const float dist = sqrtf(t->d2) - 32; !(ps.pm_flags & 1) && dist > 0) { cmd->meleeChargeYaw = atan2f(t->aim[1] - eye[1], t->aim[0] - eye[0]) * 57.29578f; cmd->meleeChargeDist = (int)fminf(255, dist); static int told; if (told++ < 8) printf("VITA knife: at %d s after thing %d, %d away\n", level.time / 1000, t->ent, (int)dist); }
    }
    if (s_knife.state == 1 && ps.weaponstate == 17) s_knife.state = 2;
    if (s_knife.state == 2)
    {
        const Target *t = nullptr; for (int i = 0; i < a.n; ++i) if (a.t[i].ent == s_knife.ent) t = &a.t[i];
        if ((ps.weaponstate == 17 || ps.weaponstate == 19) && t) { float d[3] = { t->aim[0] - ps.origin[0], t->aim[1] - ps.origin[1], t->aim[2] - ps.origin[2] - ps.viewHeightCurrent }, to[3]; vectoangles(d, to); s_knife.pitch = AngleNormalize180(to[0]); s_knife.yaw = to[1]; s_knife.on = true; } else s_knife.on = false, s_knife.state = 0;
    }
    else s_knife.on = false;
}
// ---- the picture ----
bool vita_aim_look(float x, float y, float side, const float *eye, float fov, float ads, float dt, float *slow, float *pitch, float *yaw) // true: the knife has the view
{
    if (s_knife.on) { const float f = fminf(1, 40 * dt); *yaw += AngleNormalize180(s_knife.yaw - *yaw) * f; *pitch += (s_knife.pitch - *pitch) * f; return true; }
    slow[0] = slow[1] = 1; const Aim &a = s_aim[__atomic_load_n(&s_now, __ATOMIC_ACQUIRE)]; if (!g_aimOn || !a.n) { s_locked = 1023; return false; }
    Look l; lookAt(l, eye, *pitch, *yaw, fov); const float range = a.range[0] + (a.range[1] - a.range[0]) * ads, s = 0.4f + 0.1f * ads;
    if (a.slow && best(a, l, range, SLOW_W, SLOW_W)) slow[0] = slow[1] = s; s_said = slow[0];
    const int before = s_locked; s_locked = 1023; if (!a.lock || (fabsf(x) < 0.05f && fabsf(y) < 0.05f && fabsf(side) < 0.05f)) return false;
    if (const Target *t = best(a, l, range, SLOW_W, SLOW_W, before); t && t->d2 > 0) // the view goes along with them
    {
        s_locked = t->ent; float v[3]; Vec3Sub(t->vel, a.vel, v); const float arc = 180 / (sqrtf(t->d2) * 3.1415927f) * 0.6f * dt; *yaw += Vec3Dot(v, l.axis[1]) * arc; if (vita_mp()) *pitch -= Vec3Dot(v, l.axis[2]) * arc; // Zombies turns this off (_zombiemode: aim_lockon_pitch_strength 0)
    }
    return false;
}
