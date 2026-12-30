// vita/mp.cpp: the multiplayer game (the maps mp_..., without bo1_zombies). The engine runs it as a server; the player at this Vita sits in slot 0, the original bot script (_bot.gsc) fills the others.
#include <clientscript/cscr_vm.h>
#include <game_mp/g_spawn_mp.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "join.h"
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_misc_mp.h>
#include <game/g_weapon.h>
#include <game/g_items.h>
#include <game_mp/g_utils_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server_mp/sv_bot_mp.h>
#include <server/sv_game.h>
#include <client_mp/sv_client_mp.h>
#include <clientscript/cscr_stringlist.h>
#include <universal/dvar.h>
#include <database/db_registry.h>
#include <xanim/xmodel.h>
#include <bgame/bg_weapons.h>
#include <qcommon/cmd.h>
#include <bgame/bg_weapons_def.h>
#include <game_mp/g_combat_mp.h>
#include "test.h"
extern bot_info_t botInfos[32]; static void fall(gentity_s *e, gentity_s *by) { if (e->client->sess.sessionState != SESS_STATE_PLAYING) return; bgs_t *const was = bgs; bgs = &level_bgs; e->flags &= ~3; e->health = 0; e->client->ps.stats[0] = 0; player_die(e, by, by, 100000, by == e ? 13 : 1, by == e ? 0 : by->client->ps.weapon, 0, by == e ? HITLOC_NONE : (hitLocation_t)4, 0); bgs = was; } // as Cmd_Kill_f
const char *vita_args(void); bool vita_pad_command(gentity_s *player, usercmd_s *cmd); extern bool g_vitaWatch;
bool vita_mp(void) { static const bool m = !strstr(vita_args(), "bo1_zombies 1"); return m; }
static const char *words(int i) { return sv.configstrings[i] ? SL_ConvertToString(sv.configstrings[i], SCRIPTINSTANCE_SERVER) : ""; }
// What a menu tells the level's scripts, as Script_ScriptMenuResponse sends it: "mr <level> <number of the menu> <answer>".
static void vita_guns_missing(void)
{
    for (int i = 1; i < 2048; ++i) { const WeaponVariantDef *v = i < (int)BG_GetNumWeapons() ? BG_GetWeaponVariantDef(i) : nullptr; if (!v || !v->weapDef || !v->weapDef->gunXModel) continue; for (int k = 0; k < 16; ++k) { const XModel *m = v->weapDef->gunXModel[k]; if (!m || !m->name) continue; char q[160]; snprintf(q, sizeof q, "ux0:data/blackops/gfx/guns/%s.gun", m->name); if (FILE *f = fopen(q, "rb")) fclose(f); else printf("VITA say: %s holds %s: not on the card\n", v->szInternalName, m->name); } }
}
bool vita_guest(const client_t *client); // join.cpp
void vita_mp_answer(const char *menu, const char *answer)
{
    int i = 0; while (i < 32 && strcmp(words(2548 + i), menu)) ++i; if (i == 32) { printf("VITA mp: no menu %s\n", menu); return; }
    char s[160]; snprintf(s, sizeof s, "mr %d %d %s", sv_serverId_value, i, answer); if (vita_joined()) vita_join_say(s); else SV_ExecuteClientCommand(&svs.clients[0], s, 1, 0); printf("VITA mp: %s answers %s\n", menu, answer);
}
void vita_mp_auto(void) // checks: vita_auto <team> <class>, chosen without the menus
{
    static const char *const a = strstr(vita_args(), "vita_auto "); static int step; if (a && step < 2) { static int at; if (!at) at = svs.time; char t[2][32] = {}; sscanf(a + 10, "%31s %31s", t[0], t[1]); const bool alone = *t[0] == '-' /* no sides: only the class */; if (alone && !step) step = 1; if (svs.time > at + (alone ? 5000 : 1500 * (step + 1))) { vita_mp_answer(step ? "changeclass" : "team_marinesopfor", t[step]); ++step; } }
}
bool vita_mp_command(client_t *client, usercmd_s *cmd) // g_sp_client.cpp: false: the game's own bot plays
{
    const gentity_s *e = client->gentity; if (client->header.state == CS_ACTIVE) vita_mp_auto();
    static const char *say = strstr(vita_args(), "vita_say "); if (say) { float at; char d[48], v[48]; int n; if (sscanf(say + 9, "%f,%47[^,],%47[^/ ]%n", &at, d, v, &n) == 3) { if (level.time / 1000.0f > at) { float to[3], look[3] = {}; if (!strcmp(d, "guns")) vita_guns_missing(); else if (!strcmp(d, "spy")) for (int t = 0; t < 4; ++t) level.teamHasSpyplane[t] = atoi(v); else if (!strcmp(d, "show")) printf("VITA say: %s is %s; holds %d, slot 4 %d\n", v, Dvar_GetVariantString(v), client->gentity->client->ps.weapon, client->gentity->client->ps.actionSlotParam[3].specifyWeapon.index); else if (!strcmp(d, "streak")) { extern int vita_giveStreak; printf("VITA say: gives with %d\n", vita_giveStreak); if (vita_giveStreak) { Scr_AddInt(3, SCRIPTINSTANCE_SERVER); Scr_AddString(v, SCRIPTINSTANCE_SERVER); Scr_FreeThread(Scr_ExecEntThread(client->gentity, vita_giveStreak, 2), SCRIPTINSTANCE_SERVER); } } else if (!strcmp(d, "god")) client->gentity->flags |= 1; else if (!strcmp(d, "kill")) { gentity_s *me = client->gentity, *who = me; if (atoi(v) > 1) for (int i = 0; i < level.maxclients; ++i) { gentity_s *e = &g_entities[i]; if (e != me && e->r.inuse && e->client && e->client->sess.sessionState == SESS_STATE_PLAYING && e->client->sess.cs.team != me->client->sess.cs.team) { who = e; break; } } fall(who, me); } else if (!strcmp(d, "give")) { const int w = G_GetWeaponIndexForName(v); playerState_s &ps = client->gentity->client->ps; if (w) { G_GivePlayerWeapon(&ps, w, 0, renderOptions_s{}); Add_Ammo(client->gentity, w, 0, 999, 1); const int alt = BG_GetWeaponVariantDef(w)->altWeaponIndex; if (alt) G_GivePlayerWeapon(&ps, alt, 0, renderOptions_s{}), Add_Ammo(client->gentity, alt, 0, 999, 1); botInfos[0].weapon = w; } printf("VITA say: weapon %d alt %d\n", w, w ? BG_GetWeaponVariantDef(w)->altWeaponIndex : 0); } else if (!strcmp(d, "go")) { int best = -1; float near2 = 1e12f; for (int i = 64; i < level.num_entities; ++i) { const gentity_s *g = &g_entities[i]; if (!g->r.inuse || (g->s.eType != 6 && g->s.eType != 0 && g->s.eType != 3 && g->s.eType != 4) || !g->model) continue; const char *m = SL_ConvertToString(G_ModelName(g->model), SCRIPTINSTANCE_SERVER); if (!strstr(m, v)) continue; float q[3]; Vec3Sub(g->r.currentOrigin, client->gentity->r.currentOrigin, q); printf("VITA say: %s is thing %d at %.0f %.0f %.0f\n", m, i, g->r.currentOrigin[0], g->r.currentOrigin[1], g->r.currentOrigin[2]); if (Vec3Dot(q, q) < near2) near2 = Vec3Dot(q, q), best = i; } if (best >= 0) { float q[3]; Vec3Sub(client->gentity->r.currentOrigin, g_entities[best].r.currentOrigin, q); const float l = sqrtf(q[0] * q[0] + q[1] * q[1]) + 1; memcpy(to, g_entities[best].r.currentOrigin, 12); for (int k = 0; k < 2; ++k) to[k] += q[k] / l * 60; to[2] += 12; look[0] = 40; look[1] = atan2f(-q[1], -q[0]) * 57.29578f; TeleportPlayer(client->gentity, to, look); } } else if (!strcmp(d, "foe")) { gentity_s *g = client->gentity, *e = &g_entities[1]; const float y = g->client->ps.viewangles[1] / 57.29578f, r = fabsf((float)atof(v)); if (*v == '-') for (int i = 1; i < level.maxclients; ++i) if (gentity_s *f = &g_entities[i]; f->r.inuse && f->client && f->health > 0 && f->client->sess.cs.team == g->client->sess.cs.team) { e = f; break; } /* a friend */ for (int k = 0; k < 2; ++k) to[k] = g->client->ps.origin[k] + r * (k ? sinf(y) : cosf(y)); to[2] = g->client->ps.origin[2] + 4; look[1] = g->client->ps.viewangles[1] + 90; if (e->client) TeleportPlayer(e, to, look); } else if (!strcmp(d, "guest") && sscanf(v, "%f:%f:%f:%f", to, to + 1, to + 2, look + 1) == 4) { for (int i = 1; i < level.maxclients; ++i) if (vita_guest(&svs.clients[i]) && g_entities[i].client) TeleportPlayer(&g_entities[i], to, look); } else if (!strcmp(d, "near")) { const playerState_s &p = client->gentity->client->ps; const float y = p.viewangles[1] / 57.29578f, r = atof(v); to[0] = p.origin[0] - r * cosf(y) - 40 * sinf(y); to[1] = p.origin[1] - r * sinf(y) + 40 * cosf(y); to[2] = p.origin[2] + 4; look[1] = p.viewangles[1]; for (int i = 1; i < level.maxclients; ++i) if (vita_guest(&svs.clients[i]) && g_entities[i].client) TeleportPlayer(&g_entities[i], to, look); } else if (!strcmp(d, "at") && sscanf(v, "%f:%f:%f:%f", to, to + 1, to + 2, look + 1) == 4) TeleportPlayer(client->gentity, to, look); else Dvar_SetStringByName(d, v); printf("VITA say: %s %s at %d s\n", d, v, level.time / 1000); say = say[9 + n] == '/' ? say + 1 + n : nullptr; } } else say = nullptr; } // checks: vita_say 20,scr_givenapalm,1/40,... sets the makers' switches of the scripts (developer_script 1); god,1: nothing hurts; kill,1: the player falls; go,crate: next to the thing whose model is called so; foe,250: the other one stands that far in front; guns,1: which hand models are not on the card; at,x:y:z:yaw puts the player there
    if (g_vitaWatch) return false;
    *cmd = client->lastUsercmd; cmd->serverTime = svs.time; cmd->forwardmove = cmd->rightmove = 0; cmd->button_bits.array[0] = cmd->button_bits.array[1] = 0;
    if (client->header.state != CS_ACTIVE || !e || !e->client) return true;
    return vita_pad_command(client->gentity, cmd) || true;
}
// ---- what the server tells the player's own side (CG_DeployServerCommand) ----
// Its words come in the middle of the step and are carried out by the display's step. The numbered words (configstrings) are the server's own here (CL_GetConfigString), so of 'd' only what a client works out from them is left.
static char s_word[64][512]; static unsigned s_in, s_out; void __cdecl CG_DeployServerCommand(int localClientNum); void __cdecl CG_ParseServerInfo(int localClientNum); void __cdecl CG_ParseGameEndTime(int localClientNum); void __cdecl CG_NorthDirectionChanged(int localClientNum); void __cdecl CG_MiniMapChanged(int localClientNum);
void vita_mp_word(const char *c) { if (!strchr("BGHJL[cdefgntuv", *c)) return; if (*c == 'd') { const int n = atoi(c + 2); if (!(n == 12 || (n >= 15 && n <= 18) || n == 1548 || n == 1549 || (n >= 2532 && n < 2548))) return; } if (s_in - s_out >= 64) { static int said; if (said++ < 8) printf("VITA mp: a word lost: %.60s\n", c); return; } snprintf(s_word[s_in++ % 64], 512, "%s", c); }
#include <cgame_mp/cg_local_mp.h>
#include <sound/snd_bank.h>
extern SndBank *g_snd_banks[]; extern unsigned int g_snd_bankCount; const char *vita_args(void); extern "C" void *vita_pmem_block(void);
// A check ("+set vita_guard 1"): the sounds' lists lie still in the level's memory; whatever writes there by mistake shows.
void vita_guard(const char *where)
{
    static const bool on = strstr(vita_args(), "vita_guard 1"); static struct { uint32_t *p, *copy; unsigned n; } g[16]; static int k, said; if (!on || said > 5) return;
    if (!k) { for (unsigned i = 0; i < g_snd_bankCount && k < 16; ++i) { SndBank *b = g_snd_banks[i]; g[k].p = (uint32_t *)b->alias; g[k].n = b->aliasCount * sizeof(snd_alias_list_t) / 4; g[k].copy = (uint32_t *)malloc(g[k].n * 4); if (!g[k].copy) { printf("VITA guard: no memory\n"); break; } memcpy(g[k].copy, g[k].p, g[k].n * 4); printf("VITA guard: %s at %p, %u KB\n", b->name, (void *)g[k].p, g[k].n / 256); ++k; } printf("VITA guard: level memory at %p, me %p, level %p, g_entities %p\n", vita_pmem_block(), (void *)g_entities[0].client, (void *)&level, (void *)g_entities); }
    for (int i = 0; i < k; ++i) { for (unsigned j = 4; j < g[i].n; j += 5) g[i].copy[j] = g[i].p[j]; /* the fifth word counts */ if (memcmp(g[i].p, g[i].copy, g[i].n * 4)) { unsigned a = 0, e = g[i].n; while (g[i].p[a] == g[i].copy[a]) ++a; while (g[i].p[e - 1] == g[i].copy[e - 1]) --e; printf("VITA guard: %s, %.2f s: words %u to %u of list %d are others, at %p\n", where, level.time * 0.001f, a, e, i, (void *)(g[i].p + a)); for (unsigned j = a; j < e && j < a + 160; ++j) printf("%s%08x %.6g", (j - a) % 8 ? "  " : "\n", (unsigned)g[i].p[j], (double)*(float *)(g[i].p + j)); printf("\n"); fflush(stdout); memcpy(g[i].copy, g[i].p, g[i].n * 4); ++said; } }
}
char *__cdecl CL_GetConfigString(unsigned int); extern bool g_menuMatch;
void __cdecl CG_ClearGenericFilter(cg_s *cgameGlob); void __cdecl CG_ClearCenterPrint(int localClientNum); void __cdecl CG_CloseScriptMenu(int localClientNum, bool allowResponse); void __cdecl UI_CloseAllMenus(int localClientNum); void __cdecl CG_ScoresUp_f();
static void anew(bool round) // CG_MapRestart, what of it the display has: another round, or another match
{
    cg_s *C = CG_GetLocalClientGlobals(0); printf("VITA mp: %s begins\n", round ? "another round" : "another match"); CG_ClearGenericFilter(C); CG_ClearCenterPrint(0); C->cursorHintFade = 0; C->lastHealthLerpDelay = 1; C->v_dmg_time = 0; memset(C->viewDamage, 0, sizeof C->viewDamage); C->objectiveText[0] = 0;
    if (!round) { CG_CloseScriptMenu(0, 0); UI_CloseAllMenus(0); for (int &k : C->scoreOrder) k = 32; memset(C->teamScores, 0, sizeof C->teamScores); } C->nextSnap ? CG_ScoresUp_f() : (void)0;
}
void vita_mp_words(void)
{
    vita_guard("display");
    static bool begun; if (!begun) { begun = true; CG_ParseServerInfo(0); CG_ParseGameEndTime(0); CG_NorthDirectionChanged(0); CG_MiniMapChanged(0); }
    // A page the scripts ask for before the menus are read (team and class, right at the start) waits for them.
    static char page[64]; if (g_menuMatch && *page) { Cmd_TokenizeString(page); CG_DeployServerCommand(0); printf("VITA mp: page %s wanted\n", CL_GetConfigString(2548 + atoi(page + 2))); Cmd_EndTokenizedString(); *page = 0; }
    for (; s_out != s_in; ++s_out) { const char *w = s_word[s_out % 64]; if (*w == 'B' || *w == 'n') { anew(*w == 'n'); *page = 0; continue; } if (*w == 't') printf("VITA mp: the script opens page %.20s\n", w); if (!g_menuMatch && (*w == 't' || *w == 'u')) { snprintf(page, sizeof page, "%s", *w == 't' ? w : ""); continue; } Cmd_TokenizeString(s_word[s_out % 64]); CG_DeployServerCommand(0); Cmd_EndTokenizedString(); }
}
// For the baker (tools/models.sh, vita_models): every weapon with the models of its hands and of the world, and which of their bones it hides (the attachments it does not carry).
static void gun(XAssetHeader h, void *)
{
    const WeaponVariantDef *v = (const WeaponVariantDef *)h.data; if (!v || !v->weapDef) return; for (int k = 0; k < 2; ++k)
    {
        XModel *const *list = k ? v->weapDef->worldModel : v->weapDef->gunXModel; for (int i = 0; list && i < 16 && list[i]; ++i) { const XModel *m = list[i]; unsigned bits[5] = {}; for (int t = 0; v->hideTags && t < 32 && v->hideTags[t]; ++t) for (int b = 0; b < m->numBones; ++b) if (m->boneNames[b] == v->hideTags[t]) bits[b >> 5] |= 0x80000000u >> (b & 31); printf("VITA %s %s %d %s %x %x %x %x %x\n", k ? "worldgun" : "viewgun", v->szInternalName, i, m->name, bits[0], bits[1], bits[2], bits[3], bits[4]); }
    }
}
void vita_guns_say(void) { DB_EnumXAssets_FastFile(ASSET_TYPE_WEAPON, (void (__cdecl *)(XAssetHeader, void *))gun, nullptr, false); fflush(stdout); }
