// The test without a picture: what the engine's server thread tells the screen, and the Vita's sticks as the player's commands.
#include "bo1_web_prelude.h"
#include <universal/profile.h>
#include <universal/physicalmemory.h>
#include <game_mp/g_main_mp.h>
#include <game_mp/actor_mp.h>
#include <game/g_bsp.h>
#include <game/pathnode.h>
#include <server_mp/sv_main_mp.h>
#include <clientscript/cscr_vm.h>
#include <algorithm>
#include <utility>
#include <vector>
#include <psp2/kernel/threadmgr.h>
#include <bgame/bg_weapons.h>
#include <game/g_weapon.h>
#include <game/g_items.h>
#include <game/g_scr_vehicle.h>
#include <universal/com_math_anglevectors.h>
#include <ui/keycodes.h>
#include <bgame/bg_weapons_def.h>
#include <bgame/bg_weapons_ammo.h>
#include <bgame/bg_misc.h>
#include <server_mp/sv_bot_mp.h>
#include <clientscript/cscr_stringlist.h>
#include <game_mp/g_misc_mp.h>
#include <game_mp/g_spawn_mp.h>
#include <server/sv_world.h>
#include "test.h"
#include "platform.h"
#include "menu.h"
#include "join.h"
int vita_round(); void vita_guns_say(void); void vita_scene_dump(); void vita_scene_step(void);
#include "scene.h"
#include "aim.h"
extern PhysicalMemory g_mem;
static const float *node(int i) { return gameWorldCurrent && (unsigned)i < gameWorldCurrent->path.nodeCount ? gameWorldCurrent->path.nodes[i].constant.vOrigin : nullptr; }
// "vita_tobox" on the command line: the test player stands in front of the box that is open for use (it is somewhere else in each game)
static void tobox(gentity_s *me)
{
    static bool done; if (done || level.time < 9000) return; done = true;
    for (int i = 1; i < level.num_entities; ++i)
    {
        const gentity_s &e = g_entities[i]; const char *n = e.r.inuse && e.targetname ? SL_ConvertToString(e.targetname, SCRIPTINSTANCE_SERVER) : ""; if (strcmp(n, "treasure_chest_use") || e.r.currentOrigin[2] < -5000) continue;
        for (int k = 0; k < 4; ++k)
        {
            const float *lo = me->r.mins, *hi = me->r.maxs; float a[3] = { e.r.currentOrigin[0] + (k == 0 ? 60 : k == 1 ? -60 : 0), e.r.currentOrigin[1] + (k == 2 ? 60 : k == 3 ? -60 : 0), e.r.currentOrigin[2] + 16 }, b[3] = { a[0], a[1], a[2] - 90 }; trace_t t; memset(&t, 0, sizeof t); col_context_t c; G_TraceCapsule(&t, a, lo, hi, b, 0, 0x2810011, &c); if (t.startsolid || t.fraction >= 1) continue;
            float o[3] = { a[0], a[1], a[2] - 90 * t.fraction + 1 }; TeleportPlayer(me, o, me->client->ps.viewangles); printf("VITA test player at the box: %.0f %.0f %.0f of %.0f %.0f %.0f\n", o[0], o[1], o[2], e.r.currentOrigin[0], e.r.currentOrigin[1], e.r.currentOrigin[2]); return;
        }
    }
}
// For checks in the emulator: ux0:data/blackops/fakeplace.txt, lines "second x y z": the player stands in front of what is there and looks at it.
static void places(gentity_s *me)
{
    static struct { float at, x[3]; } plan[64]; static int plans = -1, next; if (plans < 0) { plans = 0; if (FILE *f = fopen("ux0:data/blackops/fakeplace.txt", "r")) { while (plans < 64 && fscanf(f, "%f %f %f %f", &plan[plans].at, plan[plans].x, plan[plans].x + 1, plan[plans].x + 2) == 4) ++plans; fclose(f); } }
    if (next >= plans || level.time < plan[next].at * 1000 || !me->client) return; const float *w = plan[next++].x, *lo = me->r.mins, *hi = me->r.maxs;
    for (int r = 40; r < 80; r += 12) for (int k = 0; k < 8; ++k)
    {
        const float v = k * 0.7853982f; float a[3] = { w[0] + cosf(v) * r, w[1] + sinf(v) * r, w[2] + 10 }, b[3] = { a[0], a[1], a[2] - 100 }; trace_t t; memset(&t, 0, sizeof t); col_context_t c; G_TraceCapsule(&t, a, lo, hi, b, 0, 0x2810011, &c); if (t.startsolid || t.fraction >= 1) continue;
        float o[3] = { a[0], a[1], a[2] - 100 * t.fraction + 1 }, eye[3] = { o[0], o[1], o[2] + 60 }, to[3] = { w[0], w[1], w[2] }, zero[3] = {}; memset(&t, 0, sizeof t); G_TraceCapsule(&t, eye, zero, zero, to, 0, 0x2810011, &c); if (t.fraction < 0.75f) continue;
        float look[3] = { -atan2f(w[2] - eye[2], (float)r) * 57.29578f, v * 57.29578f + 180, 0 }; if (Dvar_GetInt("vita_away")) look[0] = 0, look[1] += 180; /* the back to it: the room is seen */ while (look[1] > 180) look[1] -= 360; TeleportPlayer(me, o, look); g_view.yaw = look[1]; g_view.pitch = look[0]; printf("VITA test player at %.0f %.0f %.0f for %.0f %.0f %.0f\n", o[0], o[1], o[2], w[0], w[1], w[2]); return;
    }
    printf("VITA no place in front of %.0f %.0f %.0f\n", w[0], w[1], w[2]);
}
const char *vita_args(void);
// "vita_beside 90" or "vita_beside 90,x,y,z,yaw" (the first player there; checks with two emulators): every four seconds the others stand that far in front of the first player and look at them, a little to the side of each other.
static void beside(gentity_s *me)
{
    static const char *const a = strstr(vita_args(), "vita_beside"); static int next = 9000; if (!a || level.time < next || !me->client || me->client->sess.sessionState != SESS_STATE_PLAYING) return; next = level.time + 4000; float r = 90, at[4]; if (sscanf(a + 12, "%f,%f,%f,%f,%f", &r, at, at + 1, at + 2, at + 3) == 5) { float look[3] = { 0, at[3], 0 }; TeleportPlayer(me, at, look); g_view.yaw = at[3]; g_view.pitch = 0; }
    for (int i = 1; i < level.maxclients; ++i)
    {
        gentity_s *o = &g_entities[i]; if (!o->client || o->client->sess.connected != CON_CONNECTED || o->client->sess.sessionState != SESS_STATE_PLAYING) continue;
        for (int k = 0; k < 16; ++k)
        {
            const float v = me->client->ps.viewangles[1] * 0.017453293f + (k + 1) / 2 * (k & 1 ? 0.35f : -0.35f) + (i - 1) * 0.4f, *p = me->r.currentOrigin; float from[3] = { p[0], p[1], p[2] + 20 }, to[3] = { p[0] + cosf(v) * r, p[1] + sinf(v) * r, p[2] + 20 }; trace_t t; memset(&t, 0, sizeof t); col_context_t c;
            G_TraceCapsule(&t, from, o->r.mins, o->r.maxs, to, 0, 0x2810011, &c); if (t.fraction < 1) continue; float look[3] = { 0, v * 57.29578f + 180, 0 }, down[3] = { to[0], to[1], to[2] - 60 }; while (look[1] > 180) look[1] -= 360; memset(&t, 0, sizeof t); G_TraceCapsule(&t, to, o->r.mins, o->r.maxs, down, i, 0x2810011, &c); to[2] -= 60 * t.fraction - 1; TeleportPlayer(o, to, look); break;
        }
    }
}
void __cdecl CalculateRanks(void);
// For checks in the emulator: ux0:data/blackops/fakeuse.txt, lines "second name": everything of that targetname or script_noteworthy is used by the player (doors, lifts, the power); "second = x y z yaw pitch": the player is put there
extern bool g_vitaWatch; unsigned vita_taps_seen(void); extern "C" void vita_sticks(float *lx, float *ly, float *rx, float *ry, unsigned *b); void vita_kill(gentity_s *who); bool vita_thief(const gentity_s *e);
// +set vita_follow NAME: the left stick steers the player's vehicle along the way that the thing NAME took (the rides through Vorkuta)
volatile int g_followStick = -1;
static void follow(const gentity_s *me)
{
    static char name[64]; static int asked; if (!asked) { asked = 1; const char *p = strstr(vita_args(), "vita_follow "); if (p) sscanf(p + 12, "%63s", name); } if (!*name) return;
    static float way[1024][2]; static int n, at; const gentity_s *lead = nullptr; for (int i = 0; i < level.num_entities && !lead; ++i) { const gentity_s &e = g_entities[i]; if (e.r.inuse && e.targetname && !strcmp(SL_ConvertToString(e.targetname, SCRIPTINSTANCE_SERVER), name)) lead = &e; }
    if (lead && n < 1024) { const float *o = lead->r.currentOrigin; if (!n || hypotf(o[0] - way[n - 1][0], o[1] - way[n - 1][1]) > 60) way[n][0] = o[0], way[n++][1] = o[1]; }
    if (!(me->client->ps.eFlags & 0x4000) || !me->r.ownerNum.isDefined()) { g_followStick = -1; return; } const gentity_s &v = g_entities[me->r.ownerNum.entnum()]; const float *o = v.r.currentOrigin; { static int close0; float best = 1e9f; for (int i = close0; i < n; ++i) { const float d = hypotf(o[0] - way[i][0], o[1] - way[i][1]); if (d < best) best = d, close0 = i; } at = close0; } while (at < n && hypotf(o[0] - way[at][0], o[1] - way[at][1]) < 220) ++at; if (at >= n) { g_followStick = 128; return; }
    { const float yaw = v.r.currentAngles[1] * 0.0174532925f; if ((way[at][0] - o[0]) * cosf(yaw) + (way[at][1] - o[1]) * sinf(yaw) < 0) { g_followStick = 128; return; } } // not past yet
    float turn = atan2f(way[at][1] - o[1], way[at][0] - o[0]) * 57.29578f - v.r.currentAngles[1]; turn -= 360 * floorf(turn / 360 + 0.5f); const int x = 128 - (int)(turn * 5); g_followStick = x < 0 ? 0 : x > 255 ? 255 : x; static int said; if (level.time > said + 1000) said = level.time, printf("VITA follow: at %.0f %.0f %.0f, point %d of %d %.0f away, turn %.0f, stick %d\n", o[0], o[1], o[2], at, n, hypotf(o[0] - way[at][0], o[1] - way[at][1]), turn, g_followStick);
}
// +set vita_where_is NAME: where the thing NAME is, once a second (vehicles: with their own body)
void vita_vehicle_say(const gentity_s *e); // engine/src/physics/phys_main.cpp
static void whereis(const gentity_s *me)
{
    static char name[64]; static int asked, next, last; if (!asked) { asked = 1; const char *p = strstr(vita_args(), "vita_where_is "); if (p) sscanf(p + 14, "%63s", name); } if (!*name) return; if (level.time < last) next = 0; last = level.time; if (level.time < next) return; next = level.time + 1000;
    for (int i = 0; i < level.num_entities; ++i) { const gentity_s &e = g_entities[i]; if (!e.r.inuse || !e.targetname || strcmp(SL_ConvertToString(e.targetname, SCRIPTINSTANCE_SERVER), name)) continue; printf("VITA where %.1f s: %s (%d) at %.0f %.0f %.0f angles %.0f %.0f %.0f, the player at %.0f %.0f %.0f\n", level.time * 0.001f, name, i, e.r.currentOrigin[0], e.r.currentOrigin[1], e.r.currentOrigin[2], e.r.currentAngles[0], e.r.currentAngles[1], e.r.currentAngles[2], me->r.currentOrigin[0], me->r.currentOrigin[1], me->r.currentOrigin[2]); if (e.scr_vehicle) vita_vehicle_say(&e); }
}
static void uses(gentity_s *me)
{
    if (me->client) follow(me), whereis(me);
    static struct { float at; char n[64]; float x[5]; } plan[64]; static int plans = -1, next; if (plans < 0) { plans = 0; char line[160]; if (FILE *f = fopen("ux0:data/blackops/fakeuse.txt", "r")) { while (plans < 64 && fgets(line, sizeof line, f)) if (sscanf(line, "%f %63s %f %f %f %f %f", &plan[plans].at, plan[plans].n, plan[plans].x, plan[plans].x + 1, plan[plans].x + 2, plan[plans].x + 3, plan[plans].x + 4) >= 2) ++plans; fclose(f); } }
    static float until, face; static int killed; if (me->client && level.time < face * 1000) // "second !face until": the eyes on the nearest enemy
    {
        const gentity_s *best = nullptr; float d = 1e30f; for (int i = 32; i < level.num_entities; ++i) { const gentity_s *e = &g_entities[i]; if (!e->r.inuse || !e->actor || e->health <= 0) continue; float s = 0; for (int k = 0; k < 3; ++k) { const float x = e->r.currentOrigin[k] - me->r.currentOrigin[k]; s += x * x * (k == 2 ? 9 : 1); } if (vita_thief(e)) s *= 1e-6f; if (s < d) d = s, best = e; }
        if (best) { const float x = best->r.currentOrigin[0] - me->r.currentOrigin[0], y = best->r.currentOrigin[1] - me->r.currentOrigin[1], z = best->r.currentOrigin[2] - 24 - me->r.currentOrigin[2]; float at[3] = { me->r.currentOrigin[0], me->r.currentOrigin[1], me->r.currentOrigin[2] }, look[3] = { -atan2f(z, sqrtf(x * x + y * y)) * 57.29578f, atan2f(y, x) * 57.29578f, 0 }; TeleportPlayer(me, at, look); g_view.yaw = look[1]; g_view.pitch = look[0]; static int said; if (level.time > said + 3000) said = level.time, printf("VITA test faces %d at %.0f, %.0f away, %.1f s\n", best->s.number, best->r.currentOrigin[2], sqrtf(x * x + y * y), level.time * 0.001f); }
    }
    if (me->client && level.time < until * 1000 && level.time > killed + 1000) killed = level.time, vita_kill(me);
    if (next >= plans || level.time < plan[next].at * 1000 || !me->client) return; auto &p = plan[next++]; if (!strcmp(p.n, "!kill")) { until = p.x[0]; return; } if (!strcmp(p.n, "!face")) { face = p.x[0]; return; } if (!strcmp(p.n, "!goal")) { for (const objective_t &o : level.objectives) if (o.state == OBJST_CURRENT || o.state == OBJST_ACTIVE) { float at[3] = { o.origin[0] + p.x[0], o.origin[1] + p.x[1], o.origin[2] + p.x[2] }; if (o.entNum < 1023) for (int k = 0; k < 3; ++k) at[k] = g_entities[o.entNum].r.currentOrigin[k] + p.x[k]; float look[3] = { p.x[4], p.x[3], 0 }; TeleportPlayer(me, at, look); g_view.yaw = look[1]; g_view.pitch = look[0]; printf("VITA test player put at the goal %.0f %.0f %.0f, state %d, %.1f s\n", at[0], at[1], at[2], o.state, level.time * 0.001f); } return; } if (*p.n == '@') { for (int n = 0; n < level.num_entities; ++n) { gentity_s &e = g_entities[n]; if (!e.r.inuse || !e.targetname || strcmp(SL_ConvertToString(e.targetname, SCRIPTINSTANCE_SERVER), p.n + 1)) continue; float f[3], r[3], u[3], at[3]; AngleVectors(e.r.currentAngles, f, r, u); for (int k = 0; k < 3; ++k) at[k] = e.r.currentOrigin[k] + f[k] * p.x[0] + r[k] * p.x[1] + u[k] * p.x[2]; float look[3] = { p.x[4], p.x[3], 0 }; TeleportPlayer(me, at, look); g_view.yaw = look[1]; g_view.pitch = look[0]; printf("VITA test player put at %s, %.0f %.0f %.0f, %.1f s\n", p.n + 1, at[0], at[1], at[2], level.time * 0.001f); return; } printf("VITA test: nothing is called %s\n", p.n + 1); return; } if (!strcmp(p.n, "!back")) { void G_SP_WantRestore(); G_SP_WantRestore(); return; } if (!strcmp(p.n, "!say")) { const playerState_s &ps = me->client->ps; float q[4]; unsigned b; vita_sticks(q, q + 1, q + 2, q + 3, &b); printf("VITA test player at %.1f s: type %d flags %x eflags %x %x weapflags %x weapon %d state %d ads %.2f; view own %d tied %d; pad %x taps %x watch %d menu %d\n", level.time * 0.001f, ps.pm_type, (unsigned)ps.pm_flags, (unsigned)ps.eFlags, (unsigned)ps.eFlags2, (unsigned)ps.weapFlags, ps.weapon, ps.weaponstate, ps.fWeaponPosFrac, g_view.own, vita_tied(ps), b, vita_taps_seen(), g_vitaWatch, g_menuOpen); fflush(stdout); return; } if (!strcmp(p.n, "!die")) { void vita_die(gentity_s *); Dvar_SetBoolByName("bo1_testclient_god", false); me->flags &= ~1; vita_die(me); return; } if (!strcmp(p.n, "!god")) { Dvar_SetBoolByName("bo1_testclient_god", p.x[0] != 0); if (p.x[0] == 0) me->flags &= ~1; return; } // "second !kill until": all zombies fall, again and again; "second !back": back to the checkpoint; "second !die": the player dies
    if (*p.n == '=')
    {
        float look[3] = { p.x[4], p.x[3], 0 }, best = 0; const float a[3] = { p.x[0], p.x[1], p.x[2] + 60 }, zero[3] = {};
        if (p.x[3] > 360) for (int k = 0; k < 24; ++k) // 999: where the view is longest
        {
            const float v = k * 0.2617994f, b[3] = { a[0] + cosf(v) * 3000, a[1] + sinf(v) * 3000, a[2] }; trace_t t; memset(&t, 0, sizeof t); col_context_t c; G_TraceCapsule(&t, a, zero, zero, b, 0, 0x2810011, &c);
            if (t.fraction > best) best = t.fraction, look[1] = k * 15 > 180 ? k * 15 - 360 : k * 15;
        }
        TeleportPlayer(me, p.x, look); g_view.yaw = look[1]; g_view.pitch = look[0]; printf("VITA test player put at %.0f %.0f %.0f yaw %.0f, %.1f s\n", p.x[0], p.x[1], p.x[2], look[1], level.time * 0.001f); return;
    }
    int vita_use(const char *name, gentity_s *who); const int many = vita_use(p.n, me);
    printf("VITA test uses %s: %d things, at %.1f s, %d points\n", p.n, many, level.time * 0.001f, me->client->sess.cs.score.score);
}
// "vita_points n" on the command line: so many points once the round has begun (bo1_testclient_score only pays during the test player's own shopping list)
static void points(gentity_s *me)
{
    static const char *arg = strstr(GetCommandLineA(), "vita_points "); static bool done; if (done || !arg || level.time < 2000) return; done = true;
    me->client->sess.cs.score.score = atoi(arg + 12); CalculateRanks(); printf("VITA points: %d\n", me->client->sess.cs.score.score);
}
// "vita_weapon m16_zm" on the command line: this gun in the hand after two seconds, with ammunition; "a,b,c": the next one every five seconds
static void weapon(gentity_s *me)
{
    static const char *arg = strstr(GetCommandLineA(), "vita_weapon "), *at = arg ? arg + 12 : nullptr; static int next = 2000; if (!at || level.time < next) return; next = level.time + 5000; char n[64] = ""; int many = 0; sscanf(at, "%63[a-z0-9_+]%n", n, &many); at += many; at = *at == ',' ? at + 1 : nullptr;
    const int w = G_GetWeaponIndexForName(n); if (!w) { printf("VITA no weapon %s\n", n); next = level.time; return; } extern int vita_giveStreak; if (vita_giveStreak && strstr(n, "_zm")) /* as the scripts give it, with the look of the Pack-a-Punch */ { Scr_AddString(n, SCRIPTINSTANCE_SERVER); Scr_FreeThread(Scr_ExecEntThread(me, vita_giveStreak, 1), SCRIPTINSTANCE_SERVER); printf("VITA weapon %s: options %x\n", n, BG_PlayerWeaponOptions(&me->client->ps, w).i); return; } G_GivePlayerWeapon(&me->client->ps, w, 0, 0); Add_Ammo(me, w, 0, 999, 1); if (const int alt = BG_GetWeaponVariantDef(w)->altWeaponIndex) Add_Ammo(me, alt, 0, 999, 1); extern bot_info_t botInfos[32]; botInfos[0].weapon = w; printf("VITA weapon %s: %d\n", n, w); fflush(stdout);
}
void vita_test_frame()
{
    static unsigned char was[32]; static int wasEnt[32];
    VitaTest &t = g_vitaTest; const gentity_s *me = &g_entities[g_me]; if (!me->client || !level.actors) return;
    int alive = 0, dead = 0, dots = 0;
    for (int i = 0; i < 32; ++i)
    {
        const actor_s &a = level.actors[i]; const bool here = a.inuse && a.ent; const int now = !here ? 0 : a.ent->health > 0 ? 1 : 2;
        if (now == 2 && was[i] == 1 && wasEnt[i] == a.ent->s.number) ++t.killed;
        was[i] = now; wasEnt[i] = here ? a.ent->s.number : -1; if (!now) continue;
        alive += now == 1; dead += now == 2; t.dot[dots++] = { a.ent->r.currentOrigin[0], a.ent->r.currentOrigin[1], now };
    }
    static const int where = strstr(GetCommandLineA(), "vita_where") ? 1000 : 10000; static int next; if (level.time >= next) { next = level.time + where; const playerState_s &ps = me->client->ps; const int w = ps.weapon; if (where == 1000) printf("VITA hint: %d s kind %d text %d\n", level.time / 1000, ps.cursorHint, ps.cursorHintString); printf("VITA where: %d s player %.0f %.0f %.0f health %d points %d %s %d/%d;", level.time / 1000, me->r.currentOrigin[0], me->r.currentOrigin[1], me->r.currentOrigin[2], me->health, me->client->sess.cs.score.score, w ? BG_GetWeaponVariantDef(w)->szInternalName : "no weapon", w ? BG_GetAmmoInClip(&ps, w) : 0, w ? BG_GetAmmoNotInClip(&ps, w) : 0); for (int i = 0; i < 32; ++i) if (level.actors[i].inuse && level.actors[i].ent && level.actors[i].ent->health > 0) { const float *o = level.actors[i].ent->r.currentOrigin; printf(" %.0f %.0f %.0f,", o[0], o[1], o[2]); } for (int i = 0; i < 4; ++i) if (const gentity_s &o = g_entities[i]; &o != me && o.r.inuse && o.client && o.client->sess.connected == CON_CONNECTED) { const playerState_s &q = o.client->ps; const int v = q.weapon; printf(" player %d %.0f %.0f %.0f health %d points %d %s %d/%d;", i, q.origin[0], q.origin[1], q.origin[2], q.stats[0], o.client->sess.cs.score.score, v ? BG_GetWeaponVariantDef(v)->szInternalName : "no weapon", v ? BG_GetAmmoInClip(&q, v) : 0, v ? BG_GetAmmoNotInClip(&q, v) : 0); } printf("\n"); } // checks: does every zombie find its way
    t.dots = dots; t.alive = alive; t.dead = dead; t.levelTime = level.time; t.health = me->health; t.score = me->client->sess.cs.score.score; t.round = vita_round();
    for (int k = 0; k < 3; ++k) t.player[k] = me->r.currentOrigin[k]; t.yaw = me->client->ps.viewangles[1];
    t.node = node; t.nodes = gameWorldCurrent ? gameWorldCurrent->path.nodeCount : 0; t.pmemLow = g_mem.prim[0].pos; t.pmemHigh = g_mem.prim[1].pos; ++t.frames; t.running = 1; static const bool list = strstr(GetCommandLineA(), "vita_models"); if (list) { static bool once; if (!once) once = true, vita_guns_say(); vita_scene_dump(); } static const bool box = strstr(GetCommandLineA(), "vita_tobox"); if (!vita_joined()) { beside(&g_entities[0]); if (box) tobox(&g_entities[0]); places(&g_entities[0]); uses(&g_entities[0]); points(&g_entities[0]); weapon(&g_entities[0]); } vita_scene_step();
}
// Where the time goes. The engine says which part it is in (profile.h); a thread on another core looks once a millisecond
// and notes the part, the script function and the script command. Reading the clock at every part cost a real Vita too much.
struct ScriptFn { const char *pos; char name[44]; unsigned all, step; };
static std::vector<ScriptFn> s_fn, s_fnClient; static char s_builtin[1024][28]; static volatile unsigned s_look[SVPROF_COUNT]; static bool s_sorted; static unsigned short s_seen[256]; static volatile unsigned s_seens;
void vita_script_name(int inst, const char *pos, const char *file, const char *name)
{
    if (inst == SCRIPTINSTANCE_CLIENT) { ScriptFn f; memset(&f, 0, sizeof f); f.pos = pos; if (const char *c = file ? strrchr(file, '/') : 0) file = c + 1; snprintf(f.name, sizeof f.name, "%.18s:%s", file ? file : "", name ? name : ""); s_fnClient.push_back(f); }
    if (inst != SCRIPTINSTANCE_SERVER) return; if (s_sorted) { s_fn.clear(); s_sorted = false; }
    ScriptFn f; memset(&f, 0, sizeof f); f.pos = pos; if (const char *c = file ? strrchr(file, '/') : 0) file = c + 1; snprintf(f.name, sizeof f.name, "%.18s:%s", file ? file : "", name ? name : ""); s_fn.push_back(f);
}
const char *vita_script_where(int inst, const char *pos) { const ScriptFn *b = nullptr; for (auto &f : inst == SCRIPTINSTANCE_CLIENT ? s_fnClient : s_fn) if (f.pos <= pos && (!b || f.pos > b->pos)) b = &f; return b ? b->name : "?"; }
void vita_builtin_name(int inst, int i, const char *name) { if (inst == SCRIPTINSTANCE_SERVER && (unsigned)i < 1024 && name) snprintf(s_builtin[i], sizeof s_builtin[i], "%s", name); }
const char *vita_builtin(int i) { return (unsigned)i < 1024 && *s_builtin[i] ? s_builtin[i] : 0; }
static int sampler(SceSize, void *)
{
    for (;;)
    {
        sceKernelDelayThread(960); if (!g_svProfOn || !g_svProfThread) continue;
        const int d = g_svProfDepth; if ((unsigned)d > 63) continue; const int cat = g_svProfStack[d]; if ((unsigned)cat >= SVPROF_COUNT) continue;
        ++s_look[cat]; if (cat == SVPROF_BUILTIN && g_vitaBuiltin < SVPROF_MAX_BUILTINS) g_svProfBuiltinTicks[g_vitaBuiltin] += 1000000;
        if (cat != SVPROF_SCRIPT && cat != SVPROF_BUILTIN) continue;
        const function_frame_t *f = gScrVmPub[SCRIPTINSTANCE_SERVER].function_frame; const char *pos = f ? f->fs.pos : 0; if (!pos || !s_sorted || s_fn.empty() || pos < s_fn[0].pos) continue;
        size_t lo = 0, hi = s_fn.size(); while (hi - lo > 1) { const size_t m = (lo + hi) / 2; if (s_fn[m].pos <= pos) lo = m; else hi = m; } ++s_fn[lo].all; if (!s_fn[lo].step++ && s_seens < 256) s_seen[s_seens++] = lo;
    }
    return 0;
}
// The engine stands still: what its scripts are at, from the picture's thread, 12 looks (vita/main.cpp's watchdog).
void vita_script_spots()
{
    for (int k = 0; k < 12; ++k)
    {
        const auto &V = gScrVmPub[SCRIPTINSTANCE_SERVER]; const int d = g_svProfDepth, cat = (unsigned)d <= 63 ? g_svProfStack[d] : -1; printf("VITA stop: part %d, command %s, %d functions deep:", cat, cat == SVPROF_BUILTIN && vita_builtin(g_vitaBuiltin) ? vita_builtin(g_vitaBuiltin) : "-", V.function_count);
        for (const function_frame_t *f = V.function_frame, *b = V.function_frame_start; f && f >= b && f > V.function_frame - 6; --f) if (const char *pos = f->fs.pos; pos && s_sorted) { const ScriptFn *q = nullptr; for (auto &e : s_fn) if (e.pos <= pos && (!q || e.pos > q->pos)) q = &e; if (q && pos - q->pos < 65536) printf(" %s+%x", q->name, (unsigned)(pos - q->pos)); }
        printf("\n"); sceKernelDelayThread(7000 + 1300 * k);
    }
}
void vita_sampler_start()
{
    std::sort(s_fn.begin(), s_fn.end(), [](const ScriptFn &a, const ScriptFn &b) { return a.pos < b.pos; }); s_sorted = true; printf("VITA %u script functions\n", (unsigned)s_fn.size());
    const SceUID t = sceKernelCreateThread("looks", sampler, 0x10000100 - 30, 16384, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (t >= 0) sceKernelStartThread(t, 0, nullptr); else printf("VITA no thread for the looks: %08x\n", t);
}
void vita_step_samples(unsigned long long *ticks, long long us)
{
    unsigned n = 0, look[SVPROF_COUNT]; for (int i = 0; i < SVPROF_COUNT; ++i) n += look[i] = __atomic_exchange_n(&s_look[i], 0, __ATOMIC_RELAXED);
    if (!n) { ticks[SVPROF_OTHER] += us * 1000; return; } for (int i = 0; i < SVPROF_COUNT; ++i) ticks[i] += (unsigned long long)us * 1000 * look[i] / n;
}
static void script_top(unsigned ScriptFn::*count, int most, unsigned of)
{
    for (int k = 0; k < most; ++k) { ScriptFn *b = 0; for (auto &f : s_fn) if (f.*count && (!b || f.*count > b->*count)) b = &f; if (!b) break; if (of) printf(" %s %.1f", b->name, 100.0 * (b->*count) / of); else printf(" %s %u", b->name, b->*count); b->*count = 0; }
    for (auto &f : s_fn) f.*count = 0;
}
// every engine step longer than a 30th of a second, with what it was spent on (ticks are nanoseconds) and the scripts seen running
void vita_test_step(const unsigned long long *part, long long us)
{
    static int said, slow; if (!slow) { const char *c = strstr(GetCommandLineA(), "vita_slow "); slow = c ? atoi(c + 10) : 33; }
    if (us < slow * 1000 || said >= 200) { for (unsigned i = 0; i < s_seens; ++i) s_fn[s_seen[i]].step = 0; s_seens = 0; return; } ++said;
    printf("VITA slow step: %d.%02d s, %d ms:", level.time / 1000, level.time % 1000 / 10, (int)(us / 1000));
    static const char *name[] = { "other", "ents", "actor", "path", "anim", "trace", "script", "builtin", "snap", "client", "teammove", "physics" };
    for (int i = 0; i < SVPROF_COUNT && i < 12; ++i) if (part[i] >= 1000000) printf(" %s %d", name[i], (int)(part[i] / 1000000)); printf(" |"); script_top(&ScriptFn::step, 4, 0); s_seens = 0; printf("\n");
}
void vita_test_window(float mean, float p50, float p99, float worst, const unsigned long long *part, double scale)
{
    VitaTest &t = g_vitaTest; t.mean = mean; t.p50 = p50; t.p99 = p99; t.worst = worst; if (worst > t.worstEver && t.windows) t.worstEver = worst;
    ++t.windows; t.sumMean += mean; for (int i = 0; i < SVPROF_COUNT && i < 12; ++i) t.part[i] = (float)(part[i] * scale);
    printf("VITA test: %d s round %d alive %d killed %d mean %.2f p50 %.2f p99 %.2f worst %.2f level memory %u KB\n", level.time / 1000, t.round, t.alive, t.killed, mean, p50, p99, worst, (t.pmemLow + t.pmemSize - t.pmemHigh) >> 10);
    { static const char *end = strstr(GetCommandLineA(), "vita_end "); static bool over; if (end && !over && level.time > atoi(end + 9) * 1000) over = true, printf("VITA stop: %d s of the level, the check is over\n", level.time / 1000), fflush(stdout); } // +set vita_end 200
    unsigned n = 0; for (auto &f : s_fn) n += f.all; printf("VITA scripts, %% of %u looks:", n); if (n) script_top(&ScriptFn::all, 14, n); printf("\n");
#ifdef VITA_COUNT // the first 10 s and the loading apart from 40 s of play
    void vita_count_zero(); void vita_count_write(const char *); void vita_place_zero(); void vita_place_say(int); static int k; ++k; if (k == 2) { vita_count_write("ux0:data/blackops/count-load.profraw"); vita_count_zero(); vita_place_zero(); } if (k == 10) { vita_count_write("ux0:data/blackops/count-play.profraw"); vita_place_say(800); printf("VITA stop: counted\n"); fflush(stdout); }
#endif
}
// The player's own commands. Sticks walk and look, R shoots, L aims, X jumps, Square reloads and uses, Triangle changes the weapon, Circle crouches, down sprints, up or the left half of
// the screen throws a grenade (its upper part: monkey bombs), the right half of the screen is the knife, and so is right as long as there are no claymores. Until the first touch (or with "watch" in the menu) the test player fights on its own.
extern bool g_vitaWatch; unsigned vita_taps(void), vita_taps_seen(void); bool vita_mp(void); bool __cdecl PM_IsSprinting(const playerState_s *ps); bool vita_locate(const playerState_s &ps, usercmd_s *cmd, float lx, float ly, float rx, float ry, unsigned hit); // hud.cpp
bool vita_noammo(void); extern bot_info_t botInfos[32];
static int s_forced = -1, s_forcedAt; void vita_force_stance(int to) { s_forced = to; s_forcedAt = level.time; } // the game puts the player into a stance (SetStance, water, no room to stand): the button follows it, from the step after the next on, as on the PC
// CG_UpdateVehicleBindings, CL_CmdButtons: in the missions every vehicle's own file says which button of the pad drives, brakes and fires (the boat's gun and the Hind's rockets are its second fire). The gunner's seats use the plain fire button.
static int vehicle_gas(const vehicle_info_t &i) { return strcmp(i.name, "motorcycle_player") ? i.gasButton : K_BUTTON_LTRIG; } // the PC program puts the bike's throttle on the left, its scripts fire with the right
const char *vita_gas_command() // CG_RemapVehicleButton: the command on that button, for the hint
{
    const int e = g_me >= 0 && g_entities[g_me].client ? g_entities[g_me].client->ps.viewlocked_entNum : 1023; const scr_vehicle_s *v = (unsigned)e < 1022 ? g_entities[e].scr_vehicle : nullptr; if (!v) return nullptr;
    switch (vehicle_gas(*BG_GetVehicleInfo(v->infoIdx))) { case K_BUTTON_RTRIG: return "+attack"; case K_BUTTON_LTRIG: return "+speed_throw"; case K_BUTTON_RSHLDR: return "+frag"; case K_BUTTON_LSHLDR: return "+smoke"; case K_BUTTON_B: return "+stance"; } return nullptr;
}
template<class P> static bool vehicle_buttons(const playerState_s &ps, unsigned b, P press)
{
    if (!com_spCampaign || ps.vehiclePos || (unsigned)ps.viewlocked_entNum >= 1022) return false; const scr_vehicle_s *v = g_entities[ps.viewlocked_entNum].scr_vehicle; if (!v) return false; const vehicle_info_t &i = *BG_GetVehicleInfo(v->infoIdx);
    auto down = [&](int key) -> bool { switch (key) { case K_BUTTON_A: return b & 0x4000; case K_BUTTON_B: return b & 0x2000; case K_BUTTON_X: return b & 0x8000; case K_BUTTON_Y: return b & 0x1000; case K_BUTTON_LSHLDR: return b & 1u << 28; case K_BUTTON_RSHLDR: return b & (0x10 | 1u << 29); case K_BUTTON_LSTICK: return b & 0x40; case K_BUTTON_RSTICK: return b & (0x20 | 1u << 30); case K_BUTTON_LTRIG: return b & 0x100; case K_BUTTON_RTRIG: return b & 0x200; } return false; };
    if (down(vehicle_gas(i))) press(19), press(20), press(21); const std::pair<int, int> T[] = { { i.reverseBrakeButton, 22 }, { i.handBrakeButton, 23 }, { i.switchSeatButton, 28 }, { i.attackButton, 34 }, { i.attackSecondaryButton, 35 }, { i.moveUpButton, 36 }, { i.moveDownButton, 37 }, { i.specialAbilityButton, 39 }, { i.firePickupButton, 40 }, { i.swapPickupButton, 41 }, { i.dropDeployableButton, 42 }, { i.boostButton, 43 } }; for (const auto &t : T) if (down(t.first)) press(t.second);
    static int said; if (said != v->infoIdx + 1) said = v->infoIdx + 1, printf("VITA vehicle buttons of %s: gas %d brake %d hand brake %d fire %d second fire %d up %d down %d, camera %d, second gun %d\n", i.name, i.gasButton, i.reverseBrakeButton, i.handBrakeButton, i.attackButton, i.attackSecondaryButton, i.moveUpButton, i.moveDownButton, i.cameraMode, i.driverControlledGunPos); return true;
}
bool vita_pad_command(gentity_s *player, usercmd_s *cmd)
{
    float lx, ly, rx, ry; unsigned b; vita_sticks(&lx, &ly, &rx, &ry, &b); const playerState_s &ps = player->client->ps; static float sent[2]; static bool mine, up, sprint; static int stance, weapon;
    if (g_menuLevel) // the chair in the main menu: the right stick looks round as far as the level lets, the menu has the rest; out of the chair the player walks
    {
        cmd->angles[0] = (unsigned short)(int)((ps.viewangles[0] + ry * (g_padInvert ? -5.0f : 5.0f) - ps.delta_angles[0]) * 182.04445f); cmd->angles[1] = (unsigned short)(int)((ps.viewangles[1] - rx * 8.0f - ps.delta_angles[1]) * 182.04445f); if (b & 0x200) cmd->button_bits.setBit(0); if (b & 0x100) cmd->button_bits.setBit(11);
        if (!g_menuOpen) { cmd->forwardmove = (char)(int)(-ly * 127.0f); cmd->rightmove = (char)(int)(lx * 127.0f); if (b & 0x8000) cmd->button_bits.setBit(3), cmd->button_bits.setBit(5); if (b & 0x4000) cmd->button_bits.setBit(10); } return true;
    }
    if (g_scene && !g_view.own && vita_above_mode() >= 2) // the test player in the arcade: once the exits are marked, on to one of them (another each time)
    {
        static int from = -1, jump; if (from < 0) { const char *c = strstr(GetCommandLineA(), "vita_tour "); from = c ? atoi(c + 10) : 0; jump = 14000; } // vita_tour 5: from that round on through the arenas, 30 s each, by the game's own switch for its makers (developer_script 1)
        if (from && level.time > jump) { jump = level.time + 30000; Dvar_SetStringByName("scr_zombie_round", va("%i", from)); Dvar_SetStringByName("zombie_devgui", "round"); printf("VITA tour: round %d\n", from); from += 4; }
        const objective_t *to = nullptr; int n = 0; for (const objective_t &o : level.objectives) if (o.use3D & 1 && (o.state == OBJST_ACTIVE || o.state == OBJST_CURRENT)) ++n; int k = n ? g_vitaTest.round % n : 0; for (const objective_t &o : level.objectives) if (o.use3D & 1 && (o.state == OBJST_ACTIVE || o.state == OBJST_CURRENT) && !k--) to = &o;
        if (to) { const float yaw = atan2f(to->origin[1] - ps.origin[1], to->origin[0] - ps.origin[0]) * 57.29578f, d = (yaw - player_topDownCamAngles->current.vector[1]) / 57.29578f; cmd->angles[0] = 0; cmd->angles[1] = (unsigned short)(int)((yaw - ps.delta_angles[1]) * 182.04445f); cmd->forwardmove = (char)(int)(127 * cosf(d)); cmd->rightmove = (char)(int)(-127 * sinf(d)); if (ps.weapon) cmd->weapon = ps.weapon; mine = false; return true; }
    }
    if (vita_mp() && g_scene && !g_vitaWatch) // dead, watching the others, or choosing a place on the map
    {
        static unsigned was; const unsigned t = b | vita_taps_seen(), hit = t & ~was; if (vita_locate(ps, cmd, lx, ly, rx, ry, hit)) { was = t; vita_taps(); cmd->angles[0] = (unsigned short)(int)((ps.viewangles[0] - ps.delta_angles[0]) * 182.04445f); cmd->angles[1] = (unsigned short)(int)((ps.viewangles[1] - ps.delta_angles[1]) * 182.04445f); cmd->weapon = botInfos[0].weapon ? botInfos[0].weapon : ps.weapon; /* a script that takes the gun out again ends the choosing */ return true; } was = t;
        if (!g_view.own) { vita_taps(); mine = false; stance = 0; for (const auto &k : { std::pair<unsigned, int>{ 0x200, 0 }, { 0x100, 11 }, { 0x8000, 3 }, { 0x8000, 5 }, { 0x4000, 10 }, { 1u << 30, 2 }, { 0x10, 14 } }) if (t & k.first) cmd->button_bits.setBit(k.second); cmd->forwardmove = (char)(int)(-ly * 127.0f); cmd->rightmove = (char)(int)(lx * 127.0f); cmd->angles[0] = (unsigned short)(int)((ps.viewangles[0] + ry * (g_padInvert ? -7.0f : 7.0f) - ps.delta_angles[0]) * 182.04445f); cmd->angles[1] = (unsigned short)(int)((ps.viewangles[1] - rx * 9.0f - ps.delta_angles[1]) * 182.04445f); return true; }
    }
    const bool tied = vita_tied(ps); if (g_scene ? !g_view.own && !tied : !g_vitaPadTime || (unsigned)(vita_now_us() / 1000) - g_vitaPadTime > 5000) { mine = false; stance = 0; return false; }
    if (vita_above_mode() >= 2) // Dead Ops Arcade, with its own layout (buttons_zombietron.cfg): L the bomb, R the boost, cross uses; the right stick aims and shoots
    {
        bool fire; const float to = vita_above_yaw(lx, ly, rx, ry, mine ? sent[1] : ps.viewangles[1], &fire); sent[1] = to; sent[0] = 3; mine = true; cmd->angles[0] = (unsigned short)(int)((3 - ps.delta_angles[0]) * 182.04445f); cmd->angles[1] = (unsigned short)(int)((to - ps.delta_angles[1]) * 182.04445f);
        cmd->forwardmove = (char)(int)(-ly * 127.0f); cmd->rightmove = (char)(int)(lx * 127.0f); if (fire) cmd->button_bits.setBit(0); if (b & 0x100) cmd->button_bits.setBit(14); if (b & 0x200) cmd->button_bits.setBit(10); if (b & 0x4000) cmd->button_bits.setBit(3), cmd->button_bits.setBit(5);
        if (const int r = botInfos[0].weapon) { botInfos[0].weapon = 0; if (BG_PlayerHasWeapon(&ps, r)) weapon = r; } if (!weapon || !BG_PlayerHasWeapon(&ps, weapon)) weapon = ps.weapon; for (int k = 0; !weapon && k < 15; ++k) weapon = ps.heldWeapons[k].weapon; if (weapon) cmd->weapon = weapon; return true;
    }
    float pitch = 0, yaw = ps.viewangles[1] - rx * 9.0f;
    if (tied) yaw = ps.viewangles[1] - rx * 8.0f, pitch = ps.viewangles[0] + ry * (g_padInvert ? -5.0f : 5.0f), b |= vita_taps(); // the scene turns the head
    else if (g_scene)
    {
        auto off = [](float d) { while (d > 180) d -= 360; while (d < -180) d += 360; return fabsf(d); };
        if (mine && (off(ps.viewangles[1] - sent[1]) > 4 || off(ps.viewangles[0] - sent[0]) > 4)) { g_view.yaw = ps.viewangles[1]; g_view.pitch = ps.viewangles[0] - 360 * floorf(ps.viewangles[0] / 360 + 0.5f); } // the game turned the player: teleporter, respawn
        yaw = g_view.yaw; pitch = g_view.pitch; b |= vita_taps();
    }
    sent[0] = pitch; sent[1] = yaw; if (tied) sent[0] = 1000; /* afterwards the view starts from where the scene left it */ if (!mine) weapon = ps.weapon; mine = true;
    if (const int r = botInfos[0].weapon) { botInfos[0].weapon = 0; if (BG_PlayerHasWeapon(&ps, r)) weapon = r; } // the game's scripts choose a weapon (SwitchToWeapon): the client's part of it
    cmd->angles[0] = (unsigned short)(int)((pitch - ps.delta_angles[0]) * 182.04445f); cmd->angles[1] = (unsigned short)(int)((yaw - ps.delta_angles[1]) * 182.04445f);
    cmd->forwardmove = (char)(int)(-ly * 127.0f); cmd->rightmove = (char)(int)(lx * 127.0f); static unsigned old; const unsigned hit = b & ~old; old = b; auto press = [&](int k) { cmd->button_bits.setBit(k); };
    if (b & 0x200) press(0); if (b & 0x8000) press(3), press(5); if (b & 0x100) press(11), press(24) /* +speed_throw: aims, throws a charge, fires the left one of two guns */; { const int now = (int)(vita_now_us() / 1000); static int heldFrom, before; const bool runs = PM_IsSprinting(&ps); // IN_Stance_Down, CL_StanceButtonUpdate, IN_GoStandDown: a tap crouches, held it lies down, held while running it dives; X stands up first
        if (s_forced >= 0 && level.time > s_forcedAt + 50) stance = s_forced, s_forced = -1, heldFrom = 0; if (hit & 0x2000) { heldFrom = now | 1; if (!runs) { before = stance; stance = 1; } } if (heldFrom && b & 0x2000 && now - heldFrom >= (runs ? 200 : 300)) { stance = runs ? 3 : before >= 2 ? 0 : 2; heldFrom = 0; } if (!(b & 0x2000) && heldFrom) { if (runs) stance = 1; else if (before == 1) stance = 0; heldFrom = 0; }
        if (hit & 0x4000 && stance) stance = 0, up = true; if (!(b & 0x4000)) up = false; if (b & 0x4000 && !up) press(10); if (ps.pm_flags & 0x400) stance = 0; if (stance == 1) press(9); if (stance >= 2) press(8); if (stance == 3) press(44); } const int mines = ps.actionSlotType[3] == ACTIONSLOTTYPE_SPECIFYWEAPON && BG_PlayerHasWeapon(&ps, ps.actionSlotParam[3].specifyWeapon.index) ? ps.actionSlotParam[3].specifyWeapon.index : 0; if (b & 1u << 30 || (b & 0x20 && !mines)) press(2); if (b & 0x10 || (b & 1u << 29 && !vita_mp())) press(14); if (b & 1u << 28) press(15);
    if (hit & 0x40) sprint = !sprint; if (ly > -0.5f || b & 0x100) sprint = false; if (sprint) { press(1); if (stance != 3) stance = 0; }
    if (vita_mp() || com_spCampaign) // what steers vehicles and rockets (CL_GamepadMove, the vehicle keys): both sticks, X the car's boost, L its hand brake
    {
        auto c = [](float v) { return (char)(int)fmaxf(-127, fminf(127, v)); }; cmd->pitchmove = c(ry * (g_padInvert ? -127 : 127)); cmd->yawmove = c(-rx * 127); if (ps.eFlags & 0x4000 && !vehicle_buttons(ps, b, press)) { if (b & 0x4000) press(43); if (b & 0x100) press(23); if (b & 0x200) press(34); if (b & 0x10) press(36); if (b & 1u << 29) press(37); if (ly < 0) press(19), press(20), press(21); }
    }
    static int gun; auto carried = [](int w) { const WeaponDef *d = BG_GetWeaponDef(w); return d->inventoryType != WEAPINVENTORY_PRIMARY || (vita_mp() && d->bIsCarriedKillstreakWeapon); }; const bool back = gun && BG_PlayerHasWeapon(&ps, gun); bool has = false; int first = 0, next = 0; for (int k = 0; k < 15; ++k) if (const int w = ps.heldWeapons[k].weapon) if (!carried(w)) { if (!first) first = w; if (has && !next) next = w; if (w == weapon) has = true; } if (!has && !(weapon && BG_PlayerHasWeapon(&ps, weapon))) weapon = ps.weapon ? ps.weapon : back ? gun : first;
    if (vita_noammo() && ps.weapon && !(ps.weapFlags & 0x200) && !BG_GetWeaponDef(ps.weapon)->cancelAutoHolsterWhenEmpty) if (vita_mp() && back && carried(ps.weapon) && BG_GetWeaponDef(ps.weapon)->inventoryType != WEAPINVENTORY_ALTMODE) weapon = gun; else for (int k = 0; k < 15; ++k) if (const int w = ps.heldWeapons[k].weapon) if (w != ps.weapon && BG_GetWeaponDef(w)->inventoryType == WEAPINVENTORY_PRIMARY && BG_GetAmmoInClip(&ps, w) + BG_GetAmmoNotInClip(&ps, w) > 0) { weapon = w; break; } // CG_OutOfAmmoChange
    // CG_ActionSlotDown_f: left is slot 3 (the launcher or shotgun on the gun and back), right slot 4 (claymores and back); the display draws them there
    if (!carried(weapon)) gun = weapon;
    static int hangsOn; auto altMode = [](int w) { return w && BG_GetWeaponDef(w)->inventoryType == WEAPINVENTORY_ALTMODE; }; // the gun that the launcher in the hand is on: without it the engine puts nothing in the hand
    if (hit & 0x80) { press(47); if (ps.actionSlotType[2] == ACTIONSLOTTYPE_ALTWEAPONTOGGLE && weapon) { const int alt = altMode(weapon) && hangsOn && BG_PlayerHasWeapon(&ps, hangsOn) ? hangsOn : BG_GetWeaponVariantDef(weapon)->altWeaponIndex; if (alt && BG_PlayerHasWeapon(&ps, alt) && BG_GetAmmoInClip(&ps, alt) + BG_GetAmmoNotInClip(&ps, alt) > 0) { if (altMode(alt)) hangsOn = weapon; weapon = alt; } } }
    auto slot = [&](int k) // a weapon in a slot of its own, and back to the gun with the same button
    {
        const int w = ps.actionSlotType[k] == ACTIONSLOTTYPE_SPECIFYWEAPON ? ps.actionSlotParam[k].specifyWeapon.index : 0; if (!w || !BG_PlayerHasWeapon(&ps, w) || ps.weapFlags & 0x80 || ps.eFlags2 & 0x10000000) return; const WeaponDef *d = BG_GetWeaponDef(w); const bool some = BG_GetAmmoInClip(&ps, w) + BG_GetAmmoNotInClip(&ps, w) > 0;
        if (weapon == w) { if (gun && BG_PlayerHasWeapon(&ps, gun)) weapon = gun; } else if (some || (vita_mp() && (d->unlimitedAmmo || d->offhandSlot != OFFHAND_SLOT_EQUIPMENT || d->hasDetonator))) weapon = w; else return; if (vita_mp() && ps.eFlags & 0x300) press(5);
    };
    if (hit & 0x20 && mines) press(48), slot(3); if (vita_mp() && hit & 1u << 29 && !(ps.eFlags & 0x4000)) press(45), slot(0);
    if (vita_mp()) { static int tapped = -1000; if (hit & 0x8000) { if (level.time - tapped <= 300) press(50); tapped = level.time; } } // CL_DoubleTapButtonUpdate: sets off the charge without its detonator
    if (hit & 0x1000 && (next || first)) weapon = vita_mp() && back && carried(weapon) ? gun : next ? next : first; if (weapon) cmd->weapon = weapon; cmd->lastWeaponAltModeSwitch = altMode(weapon) ? hangsOn : 0; if (ps.weapon != weapon && ps.weaponstate == 0 && !hit && !(ps.eFlags & 0x4300) /* in a vehicle or at its gun the change has to wait */) { static int wait; if (++wait > 20) wait = 0, weapon = ps.weapon; }
    if (g_scene) vita_aim_knife(ps, cmd); return true;
}
