// see join.h
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <game_mp/g_scr_main_mp.h>
#include <game_mp/actor_mp.h>
#include <game/g_player_corpse.h>
#include <server_mp/sv_main_mp.h>
#include <server_mp/sv_bot_mp.h>
#include <server/sv_game.h>
#include <server/sv_world.h>
#include <client/cl_main.h>
#include <client/client.h>
#include <cgame_mp/cg_predict_mp.h>
#include <client_mp/cl_main_mp.h>
#include <client_mp/client_mp.h>
#include <client_mp/cl_input_mp.h>
#include <client_mp/sv_client_mp.h>
#include <client_mp/g_client_mp.h>
#include <cgame/cg_event.h>
#include <bgame/bg_local.h>
#include <bgame/bg_animation.h>
#include <bgame/bg_misc.h>
#include <bgame/bg_pmove.h>
#include <clientscript/cscr_stringlist.h>
#include <clientscript/cscr_animtree.h>
#include <qcommon/actor_model_state.h>
#include <qcommon/cm_load.h>
#include <qcommon/cm_trace.h>
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <qcommon/dobj_management.h>
#include <qcommon/msg.h>
#include <qcommon/msg_anim_commands.h>
#include <qcommon/net_chan_mp.h>
#include <universal/com_constantconfigstrings.h>
#include <universal/com_math.h>
#include <universal/dvar.h>
#include <live/live_win.h>
#include <xanim/dobj.h>
#include <xanim/dobj_utils.h>
#include <xanim/xanim.h>
#include <arpa/inet.h>
#include <malloc.h>
#include "join.h"
#include "test.h"
#include "lobby.h"
#include <psp2/kernel/threadmgr.h>
#include "link.h"
#include "scene.h"
#include "cgame.h"
#include "menu.h"
#include "platform.h"
bool vita_mp(void); void vita_mp_auto(void);
unsigned int __cdecl Sys_Milliseconds(); void vita_client_dvars(void); /* cl_main_mp.cpp */ void __cdecl CL_ServerIdChanged(int localClientNum); bool vita_pad_command(gentity_s *player, usercmd_s *cmd); void vita_restart_with(const char *map, const char *args); void vita_restart_map(const char *map); extern int g_qport; extern XModel *cached_models[512]; extern bot_info_t botInfos[32]; extern clientUIActive_t clientUIActives[1];
const AnimCommand *vita_anim_command(int message, int i); /* cg_anim_commands.cpp */ int vita_actor_list(int message, const SPActorModelState **to); /* cg_actor_model_state.cpp */
int g_me; extern bool g_vitaWatch;
static const char *s_args = ""; static const char *arg(const char *name) { const char *c = strstr(s_args, name); return c ? c + strlen(name) : nullptr; }
bool vita_joined(void) { static const bool j = arg("+set vita_join ") != nullptr; return j; }
bool vita_hosting(void) { static const bool h = arg("+set vita_host ") != nullptr; return h; }
int vita_net_players(void) { static const char *const a = arg("+set vita_host "); static const int n = a ? atoi(a) : 0; return n; }
bool vita_net_open(const char *args) // from main.cpp, before anything asks
{
    s_args = args;     if (!vita_joined() && !vita_hosting()) return false; char room[48] = ""; if (const char *r = arg("+set vita_room ")) sscanf(r, "%47[^ +\n]", room); const bool mp = strstr(args, "+map mp_"); if (!*room || !vita_link_start()) { printf("VITA join: no way out\n"); return false; }
    vita_link_room(room, mp ? 8 : 4, vita_hosting(), !mp /* a match can be joined at any time, so it stays in the list */); printf("VITA join: %s the room %s\n", vita_hosting() ? "opens" : "looks for", room); return true;
}

// ---- what the snapshots have put into the world ----
struct Thing { uint8_t there, type, tree, solid; /* tree: 1 a small one of its own, 2 a zombie's, 3 a corpse's, 4 a player's */ int16_t animtree, slot; int models; unsigned key; int linkedSolid, contents; float at[3], turned[3]; };
static Thing s_thing[1024]; static SPActorModelState s_actor[1024]; static bool s_known[1024]; /* what a zombie at this number looks like */ static uint8_t s_turn, s_seen[1024];
static int s_last = -1 /* the last message put in */, s_done /* the host's words up to here */, s_first; static bool s_ready, s_dry = true, s_words; static int s_clock, s_animTime; void vita_join_refused(const char *why); static usercmd_s s_cmd; static bool s_over, s_gone /* the way out is asked for */, s_leaves; /* by his own wish */ static int s_why; /* what the menus say about it: see vita_join_why */ static bool statsGiven(int host, uint64_t now);
bool vita_join_ready(void) { return s_ready; }
int vita_join_list(int *to, int max) { int n = 0; for (int i = 0; i < level.num_entities && n < max; ++i) if (s_thing[i].there && i != g_me) to[n++] = i; return n; }
static const char *state(void) { static const char *const S[] = { "nothing", "", "", "", "asks", "is let in", "waits for the level's words", "", "", "enters", "plays" }; const int s = clientUIActives[0].connectionState; return s >= 0 && s <= 10 ? S[s] : "?"; }
const char *vita_join_state(void) { return !vita_joined() || s_ready ? nullptr : state(); }
static const char *words(int i) { return sv.configstrings[i] ? SL_ConvertToString(sv.configstrings[i], SCRIPTINSTANCE_SERVER) : ""; }
static void unmake(int n) // its model goes
{
    Thing &t = s_thing[n]; Com_SafeServerDObjFree(n); if (t.tree == 1 && g_entities[n].pAnimTree) Com_XAnimFreeSmallTree(g_entities[n].pAnimTree); g_entities[n].pAnimTree = nullptr; t.tree = 0; t.key = 0; t.models = 0;
}
static void gone(int n) { gentity_s &e = g_entities[n]; if (e.r.linked) SV_UnlinkEntity(&e); unmake(n); e.r.inuse = 0; e.r.contents = 0; s_thing[n].there = 0; s_thing[n].linkedSolid = -1; }

// ---- the models ----
static XModel *model(int i) { if (i <= 0 || i >= 512) return nullptr; if (!cached_models[i]) { const char *n = words(1568 + i); if (*n) cached_models[i] = SV_XModelGet((char *)n); } return cached_models[i]; }
static unsigned tag(int i) { const char *n = i ? words(3115 + i) : ""; return *n ? SL_FindString(n, SCRIPTINSTANCE_SERVER) : 0; }
static bool theirs(const entityState_s &s) // CG_WhatModelShouldLocalPlayerSee: a helicopter, a car of the other side has a model of its own
{
    if (!s.enemyModel || (int)s.faction.iHeadIconTeam >> 2 == g_me) return false; int team = s.faction.iHeadIconTeam & 3; if (s.eType == ET_VEHICLE) for (int i = 0; i < level.maxclients; ++i) if (const clientInfo_t &c = level_bgs.clientinfo[i]; c.infoValid && c.attachedVehEntNum == s.number && !c.attachedVehSeat) { team = c.team; break; } if (!team) return true;
    const playerState_s &ps = g_entities[g_me].client->ps; const int who = ps.otherFlags & 2 && !ps.deltaTime ? ps.clientNum : g_me; return level_bgs.clientinfo[who].team != team;
}
static int look(const entityState_s &s, DObjModel_s *m) // which models make it (the client's CG_General, CG_Item, CG_Missile, CG_ScriptMover, CG_Actor)
{
    int n = 0; auto add = [&](XModel *x, unsigned bone, bool ignore) { if (!x) return; m[n].model = x; m[n].boneName = bone; m[n++].ignoreCollision = ignore; };
    switch (s.eType)
    {
    case ET_GENERAL: case ET_SCRIPTMOVER: if (s.solid == 0xFFFFFF) return 0; add(model(s.index.brushmodel), 0, false); if (n && s.eType == ET_SCRIPTMOVER) for (int i = 0; i < 4; ++i) { const int k = (&s.lerp.u.vehicle.gunnerAngles[0].pitch)[i]; if (!k) break; add(model(k), tag(s.lerp.u.primaryLight.colorAndExp[i]), false); } break;
    case ET_ITEM: { const WeaponDef *d = BG_GetWeaponDef(s.un3.item % 2048); const int k = s.un3.item / 2048; if (d && d->worldModel && k < 16) add(d->worldModel[k], 0, false); break; }
    case ET_MG42: add(model(s.index.brushmodel), 0, false); break;
    case ET_HELICOPTER: case ET_PLANE: case ET_VEHICLE: case ET_VEHICLE_CORPSE: add(model(theirs(s) ? s.enemyModel : s.un3.item), 0, false); if (n && (s.eType == ET_VEHICLE || s.eType == ET_VEHICLE_CORPSE)) for (int i = 0; i < 2 && s.vehicleState.attachModelIndex[i]; ++i) add(model(s.vehicleState.attachModelIndex[i]), tag(s.lerp.u.primaryLight.colorAndExp[i]), false); break;
    case ET_MISSILE: { const WeaponDef *d = BG_GetWeaponDef(s.weapon); if (d) add(d->projectileModel ? d->projectileModel : d->worldModel ? d->worldModel[0] : nullptr, 0, false); break; }
    case ET_ACTOR: case ET_ACTOR_CORPSE: if (!s_known[s.number]) return 0; { const SPActorModelState &a = s_actor[s.number]; add(model(a.modelIndex), 0, false); if (n) for (int i = 0; i < 6; ++i) if (a.attachModelIndex[i]) add(model(a.attachModelIndex[i]), tag(a.attachTagIndex[i]), a.attachIgnoreCollision >> i & 1); } break;
    default: break;
    }
    return n;
}
static unsigned keyOf(const DObjModel_s *m, int n) { unsigned k = 2166136261u + n; for (int i = 0; i < n; ++i) k = (k ^ (unsigned)(uintptr_t)m[i].model) * 16777619u, k = (k ^ m[i].boneName ^ (unsigned)m[i].ignoreCollision << 16) * 16777619u; return k ? k : 1; }
static bool dress(int n, bool anew) // true: its animations have to be told again
{
    gentity_s &e = g_entities[n]; Thing &t = s_thing[n]; const entityState_s &s = e.s; DObjModel_s m[8]; memset(m, 0, sizeof m); const int k = look(s, m); if (!k) { if (t.key) unmake(n); return false; }
    int kind = 0, slot = 0; if (s.eType == ET_ACTOR) kind = 2, slot = s_actor[n].actorNum; else if (s.eType == ET_ACTOR_CORPSE) kind = 3, slot = s.lerp.u.actor.corpseNum; else if (s.animtreeIndex) kind = 1, slot = s.animtreeIndex;
    const unsigned key = keyOf(m, k); if (!anew && t.key == key && t.tree == kind && t.slot == slot && Com_GetServerDObj(n)) return false;
    XAnimTree_s *tree = nullptr; const bool keep = !anew && t.key && t.tree == kind && t.slot == slot; if (kind == 1 && keep) tree = e.pAnimTree; else if (kind == 1) { if (t.tree == 1 && e.pAnimTree) Com_XAnimFreeSmallTree(e.pAnimTree); XAnim_s *a = Scr_GetAnims(slot, SCRIPTINSTANCE_SERVER); tree = a ? Com_XAnimCreateSmallTree(a) : nullptr; }
    else if (kind == 2) tree = G_ActorXAnimTreeSlot(slot); else if (kind == 3) tree = slot >= 0 && slot < MAX_ACTOR_CORPSES_SP ? g_scr_data.actorCorpseInfo[slot].tree : nullptr;
    if (kind == 2 && !keep && tree) XAnimClearTree(tree); // the last one's movements
    Com_SafeServerDObjFree(n); e.pAnimTree = tree; t.tree = tree ? kind : 0; t.slot = slot; t.key = key; t.models = k; if (!Com_ServerDObjCreate(m, k, tree, n)) { t.key = 0; return false; } return tree && !keep;
}

// ---- where it is, and what one bumps into ----
static bool moved(const float *a, const float *b) { return a[0] != b[0] || a[1] != b[1] || a[2] != b[2]; }
static void place(int n, int now)
{
    gentity_s &e = g_entities[n]; Thing &t = s_thing[n]; const entityState_s &s = e.s; float o[3], a[3]; if (Com_IsRagdollTrajectory(&s.lerp.pos)) memcpy(o, s.lerp.pos.trBase, 12); else BG_EvaluateTrajectory(&s.lerp.pos, now, o); BG_EvaluateTrajectory(&s.lerp.apos, now, a);
    const bool other = !t.there || t.type != s.eType; memcpy(e.r.currentOrigin, o, 12); memcpy(e.r.currentAngles, a, 12); t.type = s.eType;
    // CG_ClipMoveToEntity
    int contents = 0; float lo[3] = {}, hi[3] = {}; bool brush = false, bones = false; DObj *d = Com_GetServerDObj(n);
    if (s.eType == ET_MISSILE || s.lerp.eFlags & 1) {}
    else if (s.solid == 0xFFFFFF) { brush = true; contents = CM_ContentsOfModel(s.index.brushmodel); }
    else if (BG_ClipMoveToDobj(&s) && d && DObjHasCollmap(d)) { bones = true; contents = DObjGetContents(d); }
    else if (const int v = s.solid) { const float x = v & 255; lo[0] = lo[1] = -x; hi[0] = hi[1] = x; lo[2] = 1 - (v >> 8 & 255); hi[2] = (v >> 16) - 32; contents = s.eType == ET_PLAYER ? 0x2000000 : s.eType == ET_ACTOR ? 0x8000 : s.eType == ET_ACTOR_CORPSE ? 0x4000000 : 1; }
    if (n == g_me) contents = 0; const int solid = s.solid; if (!other && t.linkedSolid == solid && t.contents == contents && t.solid == (brush ? 1 : bones ? 2 : 0) && !moved(t.at, o) && !moved(t.turned, a)) return;
    if (brush) CM_ModelBounds(s.index.brushmodel, lo, hi); else if (bones) DObjCalcBounds(d, lo, hi); else if (!solid && d && t.key) { const float r = fmaxf(4, DObjGetRadius(d)); for (int k = 0; k < 3; ++k) lo[k] = -r, hi[k] = r; }
    e.r.bmodel = brush; e.r.svFlags = bones ? 4 : 0; e.r.contents = contents; memcpy(e.r.mins, lo, 12); memcpy(e.r.maxs, hi, 12); SV_LinkEntity(&e); e.s.solid = solid; t.linkedSolid = solid; t.contents = contents; t.solid = brush ? 1 : bones ? 2 : 0; memcpy(t.at, o, 12); memcpy(t.turned, a, 12);
}

// ---- the animations: the host's own commands (CG_SP_ReplayAnimCommands) ----
static bool s_told[1024];
static void begin(DObj *o, unsigned anim, int elapsed) // CG_AdvanceAnimCommand
{
    XAnimTree_s *t = DObjGetTree(o); if (!t->children) return; const unsigned i = XAnimGetInfoIndex(t, anim); if (!i) return; XAnimInfo *f = GetAnimInfo(i); if (f->state.currentAnimTime != 0) return;
    const float at = fmaxf(0, fminf((float)(elapsed * 0.001f * XAnimGetAverageRateFrequency(t, i) * f->state.rate), 0.999f)); f->state.currentAnimTime = f->state.oldTime = at;
}
static void order(DObj *o, XAnimTree_s *t, const AnimCommand &c)
{
    const int elapsed = level.time > c.startTime ? level.time - c.startTime : 0; const unsigned kind = c.weight > 0.001f ? 2 : 0; const int again = c.flags >> 1 & 1; const bool whole = c.flags & 1;
    switch (c.type)
    {
    case 1: if (whole) XAnimClearTreeGoalWeights(t, c.anim, c.time, -1); else XAnimClearGoalWeight(t, c.anim, c.time, (unsigned short)-1); break;
    case 2: XAnimClearTreeGoalWeightsStrict(t, c.anim, c.time, -1); break;
    case 3: if (whole) XAnimSetCompleteGoalWeight(o, c.anim, c.weight, c.time, c.rate, 0, kind, again, -1); else XAnimSetGoalWeight(o, c.anim, c.weight, c.time, c.rate, 0, kind, again, -1); begin(o, c.anim, elapsed); break;
    case 4: if (whole) XAnimSetCompleteGoalWeightKnob(o, c.anim, c.weight, c.time, c.rate, 0, kind, again, -1); else XAnimSetGoalWeightKnob(o, c.anim, c.weight, c.time, c.rate, 0, kind, again, -1); begin(o, c.anim, elapsed); break;
    case 5: if (whole) XAnimSetCompleteGoalWeightKnobAll(o, c.anim, c.root, c.weight, c.time, c.rate, 0, kind, again, -1); else XAnimSetGoalWeightKnobAll(o, c.anim, c.root, c.weight, c.time, c.rate, 0, kind, again, -1); begin(o, c.anim, elapsed); break;
    case 6: XAnimSetTime(t, c.anim, c.time, (unsigned short)-1); break;
    }
}
static void replay(int message, int only) // only: one thing anew, whatever was told before
{
    bool any = false; for (int i = 0; i < 1024; ++i)
    {
        const AnimCommand *p = vita_anim_command(message, i); if (!p) break; const AnimCommand c = *p; if (only >= 0 ? c.entnum != only : s_told[i]) continue; if (only < 0 && c.startTime < s_animTime) { s_told[i] = true; continue; }
        if ((unsigned)c.entnum >= 1024) continue; DObj *o = Com_GetServerDObj(c.entnum); if (!o) continue; XAnimTree_s *t = DObjGetTree(o); if (!t || c.anim >= t->anims->size) continue; order(o, t, c); s_told[i] = true; if (only < 0) s_animTime = c.startTime, any = true;
    }
    if (any) ++s_animTime;
}

// ---- the players ----
static void copy(char *to, const char *from, int n, int &dirty) { if (strcmp(to, from)) { snprintf(to, n, "%s", from); dirty = 1; } }
static void player(const clientState_s &c) // CG_SetNextSnap
{
    const int n = c.clientIndex; if (n < 0 || n >= level.maxclients) return; gclient_s *g = g_entities[n].client; if (!g) return; clientInfo_t &i = level_bgs.clientinfo[n]; g->sess.cs = c; g->sess.connected = CON_CONNECTED; g->sess.sessionState = SESS_STATE_PLAYING; s_seen[n] = s_turn;
    i.oldteam = i.infoValid ? i.team : c.team; i.infoValid = i.nextValid = 1; i.clientNum = n; i.team = c.team; i.ffaTeam = c.ffaTeam; i.lastStandStartTime = c.lastStandStartTime; i.needsRevive = c.needsRevive; i.rank = c.rank; i.prestige = c.prestige; i.perks[0] = c.perks[0]; i.perks[1] = c.perks[1]; i.score = c.score; i.attachedVehEntNum = c.attachedVehEntNum; i.attachedVehSeat = c.attachedVehSeat;
    snprintf(i.name, sizeof i.name, "%s", c.name); copy(i.model, c.modelindex ? words(1568 + c.modelindex) : "", 64, i.dobjDirty); for (int k = 0; k < 6; ++k) { copy(i.attachModelNames[k], c.attachModelIndex[k] ? words(1568 + c.attachModelIndex[k]) : "", 64, i.dobjDirty); copy(i.attachTagNames[k], c.attachTagIndex[k] ? words(3115 + c.attachTagIndex[k]) : "", 64, i.dobjDirty); }
}
static void body(int n) // his model and its movements, as the server's own end of a frame does it (ClientEndFrame)
{
    gentity_s &e = g_entities[n]; clientInfo_t &i = level_bgs.clientinfo[n]; if (!i.infoValid) { if (Com_GetServerDObj(n)) unmake(n); return; } i.lerpMoveDir = (float)e.s.lerp.u.loopFx.period; i.lerpLean = e.s.lerp.u.turret.gunAngles[0]; for (int k = 0; k < 3; ++k) i.playerAngles[k] = e.r.currentAngles[k];
    if (i.dobjDirty) Com_SafeServerDObjFree(n); BG_UpdatePlayerDObj(-1, Com_GetServerDObj(n), &e.s, &i, 0); BG_PlayerAnimation(-1, &e.s, &i); e.pAnimTree = nullptr; s_thing[n].tree = 4; s_thing[n].key = 1;
}

// A dead player's body: as he was, going on with the movement he had (PlayerCmd_ClonePlayer, G_RunCorpseAnimate). The bodies are the things behind the players.
static void corpse(int n, bool anew)
{
    gentity_s &e = g_entities[n]; const int k = n - 32; if ((unsigned)k >= 4 || (unsigned)e.s.clientNum >= 32) return; corpseInfo_t &c = g_scr_data.playerCorpseInfo[k]; if (!c.tree) return;
    if (anew || c.entnum != n) { Com_SafeServerDObjFree(n); c.entnum = n; const clientInfo_t &p = level_bgs.clientinfo[e.s.clientNum]; if (!p.infoValid || !p.pXAnimTree) { c.ci.infoValid = 0; return; } memcpy((void *)&c.ci, &p, sizeof c.ci); c.ci.pXAnimTree = c.tree; c.ci.dobjDirty = 1; XAnimCloneAnimTree(p.pXAnimTree, c.tree); }
    if (!c.ci.infoValid) return; if (c.ci.dobjDirty) Com_SafeServerDObjFree(n); BG_UpdatePlayerDObj(-1, Com_GetServerDObj(n), &e.s, &c.ci, 0); if (Com_GetServerDObj(n)) BG_PlayerAnimation(-1, &e.s, &c.ci); e.pAnimTree = nullptr; s_thing[n].tree = 5; s_thing[n].key = 1;
}

// ---- the host's words ----
static void vision(void) { const char *v = Info_ValueForKey((char *)words(1550), va("%i", g_me)); char n[64]; int ms = 0; if (sscanf(v, " \"%63[^\"]\" %d", n, &ms) == 2 || sscanf(v, " %63s %d", n, &ms) >= 1) vita_vision(n, ms); }
// The match's settings that everybody shares (makeDvarServerInfo and the like; CG_ParseCodInfo): 150 names from the word 23 on, their values after them.
static bool s_shared; static void shared(void) { s_shared = false; int n = 0; for (int i = 23; i < 173 && *words(i); ++i, ++n) Dvar_SetFromStringByName(words(i), (char *)words(i + 150)); static int said; if (said != n) said = n, printf("VITA join: %d settings of the match\n", n); }
static void changed(int i, const char *s) { if (i >= 23 && i < 323) s_shared = true; SV_SetConfigstring(i, (char *)s); if (i > 1568 && i < 1568 + 512) { cached_models[i - 1568] = nullptr; model(i - 1568); } else if (i == 1550) vision(); }
static void word(const char *s)
{
    static char big[8192]; static int bigAt; const char c = *s; if (!c || (s[1] && s[1] != ' ' && s[1] != '\n')) return; const char *r = s[1] ? s + 2 : ""; auto number = [&](int &i) { i = atoi(r); const char *k = strchr(r, ' '); return k ? k + 1 : ""; }; int i;
    switch (c)
    {
    case 'd': { const char *v = number(i); if ((unsigned)i < 0xCBC) changed(i, v); if (vita_mp()) vita_server_command(g_me, s); return; }
    case 'x': { const char *v = number(bigAt); snprintf(big, sizeof big, "%s", v); return; }
    case 'y': case 'z': { const char *v = number(i); if (i != bigAt) return; strlcat(big, v, sizeof big); if (c == 'z' && (unsigned)i < 0xCBC) changed(i, big); return; }
    case '9': { const char *v = number(i); char t[256]; snprintf(t, sizeof t, "%s", Info_ValueForKey((char *)v, "s")); vita_event(t); for (char *k = t; *k; ++k) if (*k == '!') *k = ' '; if ((unsigned)i <= 8) vita_cgame_event(i, t); return; }
    case 'a': botInfos[0].weapon = atoi(r); return;
    case 'v': if (vita_mp()) { vita_server_command(g_me, s); return; } { Cmd_TokenizeStringNoEval(s); for (int k = 1; k + 1 < Cmd_Argc(); k += 2) if (const char *n = Cmd_Argv(k); strcasecmp(n, "cg_objectiveText") && strcasecmp(n, "hud_drawHud") && strcasecmp(n, "g_scriptMainMenu")) Dvar_SetFromStringByName(n, (char *)Cmd_Argv(k + 1)); Cmd_EndTokenizedString(); return; }
    case 'w': printf("VITA join: the host says %s\n", s); if (vita_mp()) vita_join_refused(s); s_over = true; return;
    default: vita_server_command(g_me, s);
    }
}

// ---- one snapshot ----
static void put(const clSnapshot_t &S)
{
    clientActive_t &A = clients[0]; clientConnection_t &K = clientConnections[0]; ++s_turn; if (!s_turn) memset(s_seen, 0, sizeof s_seen), s_turn = 1;
    level.previousTime = level.time; level.time = svs.time = level_bgs.time = S.serverTime; level.frametime = 50; if (S.ps.clientNum < level.maxclients) {}
    if (S.serverCommandNum - s_done > 127) { printf("VITA join: %d words of the host are gone\n", S.serverCommandNum - s_done); s_done = S.serverCommandNum - 127; } while (s_done < S.serverCommandNum) word(K.serverCommands[++s_done & 127]); if (s_shared) shared();
    memcpy((void *)&level.matchState, &A.parseMatchStates[S.parseMatchStateNum & 31], sizeof level.matchState);
    for (int i = 0; i < S.numClients; ++i) player(A.parseClients[(i + S.parseClientsNum) & 2047]); for (int i = 0; i < level.maxclients; ++i) if (s_seen[i] != s_turn && level_bgs.clientinfo[i].infoValid) { XAnimTree_s *t = level_bgs.clientinfo[i].pXAnimTree; if (g_entities[i].client) g_entities[i].client->sess.connected = CON_DISCONNECTED; gone(i); if (t) XAnimClearTree(t); memset((void *)&level_bgs.clientinfo[i], 0, sizeof(clientInfo_t)); level_bgs.clientinfo[i].pXAnimTree = t; }
    const SPActorModelState *a; const int actors = vita_actor_list(S.messageNum, &a); for (int i = 0; i < actors; ++i) if ((unsigned)a[i].entityNum < 1024) s_actor[a[i].entityNum] = a[i], s_known[a[i].entityNum] = true;
    // a zombie that became a corpse: its movements go along (CG_SP_SwapCorpseTree)
    for (int i = 0; i < S.numEntities; ++i) { const entityState_s &s = A.parseEntities[(i + S.parseEntitiesNum) & (CL_PARSE_ENTITIES_COUNT - 1)]; Thing &t = s_thing[s.number]; if (s.eType != ET_ACTOR_CORPSE || !t.there || t.type != ET_ACTOR || t.tree != 2) continue; const int c = s.lerp.u.actor.corpseNum; if (c < 0 || c >= MAX_ACTOR_CORPSES_SP) continue; XAnimTree_s *&x = G_ActorXAnimTreeSlot(t.slot), *&y = g_scr_data.actorCorpseInfo[c].tree, *z = x; x = y; y = z; t.tree = 3; t.slot = c; }
    static uint16_t anew[1024]; int news = 0, most = level.maxclients; for (int i = 0; i < S.numEntities; ++i)
    {
        const entityState_s &s = A.parseEntities[(i + S.parseEntitiesNum) & (CL_PARSE_ENTITIES_COUNT - 1)]; const int n = s.number; if ((unsigned)n >= 1022 || n == g_me) continue; gentity_s &e = g_entities[n]; Thing &t = s_thing[n]; const bool same = t.there && e.s.lerp.useCount == s.lerp.useCount, other = !t.there || t.type != s.eType || (e.s.lerp.eFlags ^ s.lerp.eFlags) & 2 || e.s.clientNum != s.clientNum;
        s_seen[n] = s_turn; memcpy((void *)&e.s, &s, sizeof e.s); e.r.inuse = 1; e.r.ownerNum = {}; e.handler = s.eType == ET_PLAYER ? 13 : s.eType == ET_MG42 ? 18 : s.eType == ET_HELICOPTER || s.eType == ET_VEHICLE || s.eType == ET_VEHICLE_CORPSE ? 26 : 0 /* whose controller poses it */; e.health = 100; if (n + 1 > most) most = n + 1;
        if (s.eType == ET_PLAYER && n < level.maxclients) { place(n, level.time); body(n); } else if (s.eType == ET_PLAYER_CORPSE) { place(n, level.time); corpse(n, other); } else { if (dress(n, !same)) anew[news++] = n; if (DObj *o = Com_GetServerDObj(n)) DObjSetHidePartBits(o, s.partBits); place(n, level.time); } t.there = 1;
    }
    for (int i = 0; i < level.num_entities; ++i) if (s_thing[i].there && s_seen[i] != s_turn && i != g_me) gone(i); level.num_entities = most;
    for (int i = 0; i < most; ++i) if (Com_GetServerDObj(i) && s_thing[i].tree) { gentity_s *e = &g_entities[i]; SV_DObjInitServerTime(e, 0.05f); SV_DObjUpdateServerTime(e, 0.05f, 0); }
    memset(s_told, 0, sizeof s_told); for (int i = 0; i < news; ++i) replay(S.messageNum, anew[i]); replay(S.messageNum, -1); s_last = S.messageNum; s_ready = true;
}

// ---- oneself: the host's word on it, and the moves it has not seen yet (CG_PredictPlayerState) ----
static void me(void)
{
    clientActive_t &A = clients[0]; const clSnapshot_t &S = A.snapshots[s_last & 31]; gentity_s &e = g_entities[g_me]; gclient_s *g = e.client; memcpy((void *)&g->ps, &S.ps, sizeof g->ps); static int fired; if (g->ps.predictableEventSequence < fired - 16) fired = g->ps.predictableEventSequence;
    static pmove_t move; pmove_t *const p = &move; playerState_s &ps = g->ps; const bool walks = ps.pm_type != 5 && ps.pm_type != 4 && ps.clientNum == g_me && !(ps.eFlags & 0x4300) /* at a turret, in a vehicle: the host moves it */ && !ps.deltaTime; /* 4: not in the game yet, it lies at 0 0 0, in Five inside the walls */
    if (walks) for (int i = A.cmdNumber - 40 > 0 ? A.cmdNumber - 40 : 1; i <= A.cmdNumber; ++i)
    {
        const usercmd_s &c = A.cmds[i & 127]; if (c.serverTime <= ps.commandTime) continue; memset((void *)p, 0, 0x258); /* as the server */ p->localClientNum = -1; p->ps = &ps; p->cmd = c; p->oldcmd = A.cmds[(i - 1) & 127]; p->tracemask = ps.pm_type < 9 ? 0x2818011 : 0x810011; if (ps.pm_type == 4) p->tracemask = (p->tracemask & 0xFDFE7FFF) | 0x800; p->handler = 1;
        static const dvar_s *no; if (!no) no = Dvar_FindVar("bo1_sp_stances"); p->spDisabledStances = no ? strtoul(Dvar_GetString("bo1_sp_stances"), nullptr, 0) & 0x1C00000 : 0; Pmove(p);
    }
    ps.predictableEventSequenceOld = fired < ps.predictableEventSequence ? fired : ps.predictableEventSequence; ps.unpredictableEventSequenceOld = ps.unpredictableEventSequence; // each shot kicks once
    const int number = e.s.number; BG_PlayerStateToEntityState(&ps, &e.s, 1, 1); e.s.number = number; fired = ps.predictableEventSequence > fired ? ps.predictableEventSequence : fired;
    memcpy(e.r.currentOrigin, ps.origin, 12); for (int k = 0; k < 3; ++k) e.r.currentAngles[k] = k == 1 ? ps.viewangles[1] : 0; for (int k = 0; k < 3; ++k) e.r.absmin[k] = ps.origin[k] - 32, e.r.absmax[k] = ps.origin[k] + 72; e.s.eType = ET_PLAYER; e.handler = 13; e.r.inuse = 1; e.health = ps.stats[0]; s_thing[g_me].there = 1; s_thing[g_me].type = ET_PLAYER;
    if (g->sess.connected == CON_CONNECTED) g->sess.sessionState = ps.pm_type == 5 ? SESS_STATE_INTERMISSION : ps.pm_type == 4 || ps.clientNum != g_me ? SESS_STATE_SPECTATOR : ps.pm_type >= 9 ? SESS_STATE_DEAD : SESS_STATE_PLAYING;
}
static void command(void) // this step's stick and buttons, and the way to the host
{
    clientActive_t &A = clients[0]; clientConnection_t &K = clientConnections[0]; gentity_s &e = g_entities[g_me]; const int state = clientUIActives[0].connectionState; if (state != CA_PRIMED && state != CA_ACTIVE) { if (state == CA_CONNECTED && CL_ReadyToSendPacket(0)) CL_WritePacket(0); return; }
    s_cmd.forwardmove = s_cmd.rightmove = 0; s_cmd.button_bits.array[0] = s_cmd.button_bits.array[1] = 0; if (s_ready) { s_clock += 50; if (s_clock < level.time) s_clock = level.time; if (s_clock > level.time + 200) s_clock = level.time + 200; }
    if (vita_mp()) { if (s_ready && e.client) vita_mp_auto(), vita_pad_command(&e, &s_cmd); }
    else if (s_ready && e.client && e.health > 0 && e.client->sess.sessionState == SESS_STATE_PLAYING && !vita_pad_command(&e, &s_cmd) && g_vitaWatch) { const int t = level.time / 1000; const float yaw = e.client->ps.viewangles[1] + (t % 6 > 3 ? 5 : 0); s_cmd.angles[0] = (unsigned short)(int)(-e.client->ps.delta_angles[0] * 182.04445f); s_cmd.angles[1] = (unsigned short)(int)((yaw - e.client->ps.delta_angles[1]) * 182.04445f); static const bool still = strstr(s_args, "vita_still") != nullptr; s_cmd.forwardmove = t % 6 < 4 && !still ? 127 : 0; if (still) s_cmd.angles[1] = (unsigned short)(int)((e.client->ps.viewangles[1] - e.client->ps.delta_angles[1]) * 182.04445f); if (t % 6 == 5) s_cmd.button_bits.setBit(0); s_cmd.weapon = botInfos[0].weapon ? botInfos[0].weapon : e.client->ps.weapon; } // nobody at the pad of a test: it walks about
    if (s_ready && e.client && !vita_mp() && !g_vitaWatch && (e.client->ps.otherFlags & 2 || e.client->sess.sessionState != SESS_STATE_PLAYING)) { float lx, ly, rx, ry; unsigned b; vita_sticks(&lx, &ly, &rx, &ry, &b); if (b & 0x200) s_cmd.button_bits.setBit(0); if (b & 0x100) s_cmd.button_bits.setBit(11); } // watching: the next, the previous player
    if (s_ready && !s_cmd.weapon) s_cmd.weapon = botInfos[0].weapon ? botInfos[0].weapon : e.client->ps.weapon;
    s_cmd.serverTime = s_clock; ++A.cmdNumber; A.cmds[A.cmdNumber & 127] = s_cmd; if (s_ready) { const playerState_s &p = e.client->ps; for (int k = 0; k < 3; ++k) A.cgameOrigin[k] = p.origin[k], A.cgameVelocity[k] = p.velocity[k], A.cgameViewangles[k] = p.viewangles[k]; A.cgameBobCycle = p.bobCycle; A.cgameMovementDir = p.movementDir; A.cgamePredictedDataServerTime = p.commandTime; }
    A.cgameVehicle.inVehicle = 0; (void)K; if (CL_ReadyToSendPacket(0)) CL_WritePacket(0);
}

// ---- the way in ----
void vita_join_gamestate(msg_t *msg) // CL_ParseGamestate: the level's words as they are at the host
{
    clientActive_t &A = clients[0]; clientConnection_t &K = clientConnections[0]; K.connectPacketCount = 0; CL_ClearState(0); MSG_ClearLastReferencedEntity(msg); K.serverCommandSequence = s_done = MSG_ReadLong(msg); char map[32], type[32]; MSG_ReadString(msg, map, 32); MSG_ReadString(msg, type, 32); MSG_ReadLong(msg);
    if (strcasecmp(map, Dvar_GetString("mapname")) || (vita_mp() && strcasecmp(type, Dvar_GetString("g_gametype")))) { s_gone = true; printf("VITA join: the host plays %s %s, here is %s\n", map, type, Dvar_GetString("mapname")); { char a[250], r[48] = ""; if (const char *q = arg("+set vita_room ")) sscanf(q, "%47[^ +\n]", r); if (vita_mp()) snprintf(a, sizeof a, "+set vita_match 1 +set vita_room %s +set vita_join 1 +set bo1_testclient 0 +set g_gametype %s ", r, type); else snprintf(a, sizeof a, "%s+set vita_room %s +set vita_join 1 +set bo1_testclient 0 ", arg("+set vita_lobby ") ? "+set vita_lobby 1 " : "", r); vita_restart_with(map, a); } s_over = true; }
    if (CCS_ShouldLoadConstConfigStrings(1)) CCS_LoadConstantConfigStrings(map, type); else CCS_ClearConstantConfigStrings(); static uint8_t given[0xCBC]; memset(given, 0, sizeof given); int differ = 0, shown = 0, count = 0, lines = 0;
    auto give = [&](int i, const char *s) { given[i] = 1; const char *was = words(i); if (i >= 1547 ? strcasecmp(was, s) : strcmp(was, s)) { ++differ; if (i > 23 && shown < 24) ++shown, printf("VITA join: word %d is \"%.40s\", was \"%.40s\"\n", i, s, was); if (!sv.configstrings[i]) sv.configstrings[i] = SL_GetString_(SCRIPTINSTANCE_SERVER, "", 0, 19); SV_SetConfigstring(i, (char *)s); if (i > 1568 && i < 1568 + 512) cached_models[i - 1568] = nullptr; } };
    for (int c; (c = MSG_ReadByte(msg)) != svc_EOF && !msg->overflowed;)
    {
        if (c == svc_configstring)
        {
            int last = -1, n = MSG_ReadShort(msg), k = 0; count = n; while (k < 0xCBC && !CCS_GetConfigStringNum(k)) ++k; auto next = [&]() { return k < 0xCBC ? CCS_GetConfigStringNum(k) : 0; };
            for (; n > 0 && !msg->overflowed; --n) { const int i = MSG_ReadBit(msg) ? last + 1 : MSG_ReadBits(msg, 12); if ((unsigned)i >= 0xCBC) { msg->overflowed = 1; break; } while (next() && next() < i) give(next(), CCS_GetConfigStringValue(k)), ++k; if (next() == i && i) ++k; give(i, MSG_ReadBigString(msg)); last = i; }
            while (next()) give(next(), CCS_GetConfigStringValue(k)), ++k;
        }
        else if (c == 4) { const unsigned n = MSG_ReadEntityIndex(msg, g_entNumBits); if (n >= 1024) { msg->overflowed = 1; break; } entityState_s none; memset((void *)&none, 0, sizeof none); MSG_ReadDeltaEntity(msg, 0, &none, &A.entityBaselines[n], n); ++lines; }
        else if (c == 3) MSG_ReadLong(msg); else { printf("VITA join: the level's words cannot be read (%d)\n", c); msg->overflowed = 1; }
    }
    if (msg->overflowed) return; for (int i = 0; i < 0xCBC; ++i) if (!given[i] && *words(i)) { ++differ; if (i > 23 && shown < 24) ++shown, printf("VITA join: word %d is empty, was \"%.40s\"\n", i, words(i)); SV_SetConfigstring(i, (char *)""); if (i > 1568 && i < 1568 + 512) cached_models[i - 1568] = nullptr; }
    K.clientNum = MSG_ReadLong(msg); K.checksumFeed = MSG_ReadLong(msg); g_me = K.clientNum >= 0 && K.clientNum < level.maxclients ? K.clientNum : 0; for (int i = 1; i < 512; ++i) model(i); vision(); CL_ServerIdChanged(0); shared(); s_words = true; s_ready = false; s_last = -1; s_animTime = 0; s_dry = true; clientUIActives[0].connectionState = CA_PRIMED;
    printf("VITA join: %d words, %d of them not as here, %d things; this is player %d\n", count, differ, lines, g_me); fflush(stdout);
}
static bool start(void)
{
    static int is; if (is) return is == 1; is = 2; if (!vita_client_memory()) return false; vita_client_dvars(); clientUIActives[0].connectionState = CA_DISCONNECTED; g_qport = Sys_Milliseconds() & 0x7fff;
    int n = 0; for (int i = 0; i < level.num_entities; ++i) { gentity_s &e = g_entities[i]; if (e.r.linked) SV_UnlinkEntity(&e); Com_SafeServerDObjFree(i); if (e.r.inuse) ++n; if (e.pAnimTree) Com_XAnimFreeSmallTree(e.pAnimTree); e.pAnimTree = nullptr; e.r.inuse = 0; e.r.contents = 0; e.r.bmodel = 0; memset((void *)&e.s, 0, sizeof e.s); e.s.number = i; s_thing[i].linkedSolid = -1; } // the level's own things make room for the host's
    for (int i = 0; i < level.maxclients; ++i) if (!g_entities[i].client) g_entities[i].client = &level.clients[i]; bgs = nullptr; printf("VITA join: %d things of this level put away\n", n); is = 1; return true;
}
void vita_join_step(void)
{
    vita_lobby_level();
    cls.realtime = Sys_Milliseconds(); static uint64_t told; static int stale; SV_ResetSkeletonCache(); if (!start() || s_over) { if (s_over && !s_gone) s_gone = true, printf("VITA join: over\n"), vita_mp() ? vita_restart_with("mp", s_why ? va("+set vita_why %d ", s_why) : "") : vita_restart_map("frontend"); return; }
    clientActive_t &A = clients[0]; clientConnection_t &K = clientConnections[0]; auto &state = clientUIActives[0].connectionState; const link_view v = vita_link_view(); const uint64_t now = vita_now_us(); const bool in = v.state == LINK_ROOM && v.host && v.host != v.me;
    if (!s_ready) { void vita_loading_waits(void); vita_loading_waits(); } if (now - told > 5000000) { told = now; if (!s_ready) printf("VITA join: %s; link %d, host %d of %d, %s\n", ::state(), v.state, v.host, v.n, v.error); }
    if (state < CA_CONNECTING && in && statsGiven(v.host, now)) { memset(&K.serverAddress, 0, sizeof K.serverAddress); K.serverAddress.type = NA_IP; K.serverAddress.ip[0] = 10; K.serverAddress.ip[1] = 66; K.serverAddress.ip[3] = v.host; K.serverAddress.port = htons(28960); K.qport = g_qport; K.connectTime = -99999; K.connectPacketCount = 0; state = CA_CONNECTING; printf("VITA join: asks player %d of the room\n", v.host); }
    if (state >= CA_CONNECTING && state < CA_CONNECTED) CL_CheckForResend(0);
    if (state >= CA_CONNECTING && v.state == LINK_ROOM && K.serverAddress.ip[3]) { static uint64_t since; bool there = false; for (int i = 0; i < v.n; ++i) there |= v.who[i].id == K.serverAddress.ip[3]; if (there) since = 0; else if (!since) since = now; else if (now - since > 2000000) { printf("VITA join: the host has left\n"); s_why = 1; s_over = true; return; } }
    if (state >= CA_CONNECTED && cls.realtime - K.lastPacketTime > 20000) { printf("VITA join: nothing from the host for 20 s\n"); s_why = 1; s_over = true; return; }
    bgs_t *const was = bgs; bgs = &level_bgs; if (state >= CA_PRIMED)
    {
        const int newest = A.snap.valid ? A.snap.messageNum : -1; int wait = 0, next = -1; if (newest > s_last) for (int m = s_last < newest - 30 ? newest - 30 : s_last + 1; m <= newest; ++m) if (const clSnapshot_t &S = A.snapshots[m & 31]; S.valid && S.messageNum == m && A.parseEntitiesNum - S.parseEntitiesNum <= CL_PARSE_ENTITIES_COUNT) { if (next < 0) next = m; ++wait; }
        if (s_dry && wait >= 2) s_dry = false; if (!wait && !s_dry) s_dry = true, ++stale; if (!s_dry || (!s_ready && wait)) for (int k = wait > 6 ? wait - 2 : wait > 3 ? 2 : 1; k > 0 && next >= 0; --k)
        {
            const clSnapshot_t S = A.snapshots[next & 31]; if (!s_ready) printf("VITA join: the first snapshot, %d things, at %d ms\n", S.numEntities, S.serverTime); put(S); if (state == CA_PRIMED) state = CA_ACTIVE, s_clock = level.time;
            int m = next + 1; for (next = -1; m <= newest; ++m) if (const clSnapshot_t &T = A.snapshots[m & 31]; T.valid && T.messageNum == m) { next = m; break; }
        }
    }
    command(); if (s_ready) { me(); body(g_me); } bgs = was;
    static int next; if (s_ready && level.time > next) { next = level.time + 10000; int things = 0, zombies = 0; for (int i = 0; i < level.num_entities; ++i) things += s_thing[i].there, zombies += s_thing[i].there && s_thing[i].type == ET_ACTOR; printf("VITA join: %d s, %d things, %d zombies, ping %d ms, %d times without news\n", level.time / 1000, things, zombies, A.snap.ping, stale); }
}

// ---- the other side: the host looks who has left the room, and leaves it itself before the program starts anew ----
// Dead Ops Arcade: the numbers beside each name and the arrows at the exits; the snapshots carry neither (the single player game sent them with its scores)
enum { W_ARCADE = 5 }; extern int g_vitaArcade[4][5]; extern char g_vitaMarkText[32][128]; struct Arcade { unsigned char version, marks; short v[4][5]; struct { unsigned char index, state, any[2]; float at[3]; } mark[6]; };
static bool arcade(void) { static int is; if (!is) is = strcmp(Dvar_GetString("mapname"), "zombietron") ? 2 : 1; return is == 1; }
static void tellArcade(uint64_t now)
{
    static uint64_t next, last; static Arcade was; if (!arcade() || now < next) return; next = now + 200000; Arcade a; memset(&a, 0, sizeof a); a.version = 1; for (int i = 0; i < 4; ++i) for (int k = 0; k < 5; ++k) a.v[i][k] = (short)g_vitaArcade[i][k];
    for (int i = 0; i < 32 && a.marks < 6; ++i) if (const objective_t &o = level.objectives[i]; o.use3D & 1 && (o.state == OBJST_ACTIVE || o.state == OBJST_CURRENT)) { auto &m = a.mark[a.marks++]; m.index = i; m.state = o.state; memcpy(m.at, o.origin, 12); }
    if (!memcmp(&a, &was, sizeof a) && now - last < 3000000) return; if (vita_link_send(0, W_ARCADE, &a, sizeof a)) was = a, last = now;
}
// ---- statistics: rank, classes, points ----
// On the PC the server fetches them from Activision and writes them back. Here they are on each Vita's own card: whoever joins hands them to the host first, and gets them back whenever the host's game saves (web_stats.cpp).
enum { W_STATS = 6, W_GOT, W_BYE, W_OVER, W_AGAIN }; struct Part { unsigned char version, which, at, of; unsigned short n, whole; unsigned char d[2800]; }; enum { STATS = 40548 };
unsigned char *LiveStats_OfflineBuffer(int combatTraining); void LiveStats_OfflineSave(void); bool LiveStats_OfflineGood(const void *stats, int combatTraining); void SV_Profile_Save(client_t *client); unsigned int __cdecl MSG_CompressWithZLib(unsigned __int8 *, unsigned int, unsigned __int8 *, unsigned int); unsigned int __cdecl MSG_DecompressWithZLib(unsigned __int8 *, unsigned int, unsigned __int8 *, unsigned int);
static struct Given { int id, which; unsigned parts; uint8_t *z, *stats; bool whole, told; uint64_t since; } s_given[8]; static bool s_got, s_saved;
static bool training(void) { return xblive_basictraining && xblive_basictraining->current.enabled; }
static bool sendStats(int to, const void *stats)
{
    static uint8_t z[24000]; static Part p; const unsigned n = MSG_CompressWithZLib((uint8_t *)stats, STATS, z, sizeof z); if (!n) { printf("VITA stats: cannot be packed\n"); return false; } const int of = (n + sizeof p.d - 1) / sizeof p.d;
    for (int i = 0; i < of; ++i) { p.version = 1; p.which = training(); p.at = i; p.of = of; p.whole = n; p.n = i + 1 < of ? sizeof p.d : n - i * sizeof p.d; memcpy(p.d, z + i * sizeof p.d, p.n); if (!vita_link_send(to, W_STATS, &p, offsetof(Part, d) + p.n)) return false; } printf("VITA stats: %u bytes to %d\n", n, to); return true;
}
static Given *given(int id, bool make) { for (Given &g : s_given) if (g.id == id) return &g; if (make) for (Given &g : s_given) if (!g.id) { g.id = id; return &g; } return nullptr; }
static bool part(Given &g, const unsigned char *b, int n) // true: that was the last one, and it is whole
{
    const Part &p = *(const Part *)b; if (n < (int)offsetof(Part, d) || p.version != 1 || p.n + (int)offsetof(Part, d) > n || !p.of || p.at >= p.of || p.of > 9 || p.at * sizeof p.d + p.n > p.whole) return false; if (!g.z && !(g.z = (uint8_t *)malloc(9 * sizeof p.d))) return false; if (!g.stats && !(g.stats = (uint8_t *)malloc(STATS))) return false;
    if (!p.at) g.parts = 0; memcpy(g.z + p.at * sizeof p.d, p.d, p.n); g.parts |= 1u << p.at; g.which = p.which; if (g.parts != (1u << p.of) - 1) return false; g.parts = 0; const bool ok = MSG_DecompressWithZLib(g.z, p.whole, g.stats, STATS) == STATS; if (!ok) printf("VITA stats: from %d, not readable\n", g.id); return ok;
}
static int guest(const client_t *c) { const netadr_t &a = c->header.netchan.remoteAddress; return c->header.state && a.type == NA_IP && a.ip[0] == 10 && a.ip[1] == 66 ? a.ip[3] : 0; }
bool vita_guest(const client_t *c) { return guest(c) != 0; }
// The online service gave everybody a number; here it holds for the match: the pages after it find their own line with it, and the one who got the better of them.
unsigned long long vita_xuid_of(const client_t *c) { return c == svs.clients ? 0x10000 : guest(c) ? 0x10000 + guest(c) : 0; } unsigned long long vita_xuid(void) { return vita_joined() ? 0x10000 + vita_link_view().me : 0x10000; }
bool vita_guest_stats(const client_t *c, unsigned char *to) { const Given *g = given(guest(c), false); if (!g || !g->whole || g->which != training()) return false; memcpy(to, g->stats, STATS); return true; }
void vita_guest_save(const client_t *c, const unsigned char *stats) { if (Given *g = given(guest(c), false)) if (g->whole && memcmp(g->stats, stats, STATS)) { memcpy(g->stats, stats, STATS); } if (guest(c)) sendStats(guest(c), stats); }
static bool statsGiven(int host, uint64_t now) // the guest, before he asks to be let in
{
    if (!vita_mp() || s_got) return true; static uint64_t last, first; if (!first) first = now; if (now - first > 12000000) { printf("VITA stats: the host does not answer\n"); return true; } if (now - last > 3000000) { last = now; if (const uint8_t *b = LiveStats_OfflineBuffer(training())) sendStats(host, b); else s_got = true; } return false;
}
// Bots fill the sides in Combat Training: a friend who comes takes the place of one, first on the host's side (_bot.gsc counts the friends the same way).
static bool room(Given &g, uint64_t now)
{
    int free_ = 0, bot = -1, all = Dvar_GetInt("sv_maxclients"); const int mine = level_bgs.clientinfo[0].team; for (int i = 1; i < all && i < level.maxclients; ++i) { const client_t &c = svs.clients[i]; if (!c.header.state) ++free_; else if (c.header.state >= CS_CONNECTED && c.bIsTestClient && (bot < 0 || (level_bgs.clientinfo[i].team == mine && level_bgs.clientinfo[bot].team != mine))) bot = i; }
    if (bot >= 0 && !g.since) { g.since = now; printf("VITA join: bot %d makes room\n", bot); SV_DropClient(&svs.clients[bot], "EXE_DISCONNECTED", true, false); return false; } return free_ > 0 || (g.since && now - g.since > 8000000);
}
static void statsWord(int from, int code, const unsigned char *p, int n)
{
    const link_view v = vita_link_view(); if (code == W_GOT && from == v.host) s_got = true; else if (code == W_OVER && vita_joined() && from == v.host) { printf("VITA join: the host has ended the match\n"); s_why = 1; s_over = true; }
    else if (code == W_STATS && vita_joined()) { static Given back; if (from == v.host && part(back, p, n) && back.which == training() && LiveStats_OfflineGood(back.stats, back.which)) if (uint8_t *b = LiveStats_OfflineBuffer(back.which)) { memcpy(b, back.stats, STATS); LiveStats_OfflineSave(); s_saved = true; printf("VITA stats: back from the host\n"); } }
    else if (code == W_STATS && vita_hosting()) { if (Given *g = given(from, true)) if (part(*g, p, n)) g->whole = true, g->told = false, printf("VITA stats: from player %d of the room\n", from); }
    else if (code == W_BYE && vita_hosting()) for (int i = 1; i < level.maxclients; ++i) if (guest(&svs.clients[i]) == from) { printf("VITA join: player %d leaves\n", i); SV_DropClient(&svs.clients[i], "EXE_DISCONNECTED", true, true); }
}
static void statsStep(const link_view &v, uint64_t now) // the host
{
    for (Given &g : s_given) if (g.id) { bool there = false; for (int i = 0; i < v.n; ++i) there |= v.who[i].id == g.id; if (!there) { free(g.z); free(g.stats); g = {}; continue; } if (g.whole && !g.told && room(g, now)) { const char ok = 1; g.told = vita_link_send(g.id, W_GOT, &ok, 1); } }
}
void vita_net_bye(void) // the match is left: what everybody has earned goes home first
{
    if (!vita_mp() || !vita_link_on() || s_over) return; const char w = 1; if (vita_hosting()) { for (int i = 1; i < level.maxclients; ++i) if (guest(&svs.clients[i])) SV_Profile_Save(&svs.clients[i]); vita_link_send(0, W_OVER, &w, 1); vita_link_flush(1500); }
    else if (vita_joined() && s_ready) { s_leaves = true; s_saved = false; if (vita_link_send(vita_link_view().host, W_BYE, &w, 1)) for (int i = 0; i < 150 && !s_saved && vita_link_view().state == LINK_ROOM; ++i) vita_lobby_level(), sceKernelDelayThread(10000); }
}
void vita_join_refused(const char *why) // cl_main_mp.cpp: the host does not let one in, or puts one out
{
    printf("VITA join: says %s\n", why); if (s_leaves) return; s_why = strstr(why, "INVALIDPASSWORD") ? 2 : strstr(why, "ISFULL") || strstr(why, "FULL") ? 3 : strstr(why, "DIFFERENT_VER") ? 4 : strstr(why, "DEADBEAT") ? 5 : strstr(why, "PLAYERKICKED") ? 6 : 1; s_over = true;
}
const char *vita_join_why(int n) { static const char *const W[] = { "", "EXE_SERVER_DISCONNECTED", "GAME_INVALIDPASSWORD", "EXE_SERVERISFULL", "EXE_SERVER_IS_DIFFERENT_VER", "PLATFORM_WAGER_DEADBEAT_TITLE", "EXE_PLAYERKICKED" }; return n > 0 && n < 7 ? W[n] : ""; }
void vita_join_say(const char *c) { char t[300]; int page; char say[200]; if (sscanf(c, "mr %*d %d %199[^\n]", &page, say) == 2) snprintf(t, sizeof t, "mr %d %d %s", clients[0].serverId, page, say), c = t; CL_AddReliableCommand(0, c); } // an answer to one of the host's pages
void vita_join_word(int from, int code, const unsigned char *p, int n) // from vita_lobby_level
{
    if (vita_mp()) { statsWord(from, code, p, n); return; }
    Arcade a; if (code != W_ARCADE || !vita_joined() || !arcade() || n < (int)sizeof a || from != vita_link_view().host) return; memcpy(&a, p, sizeof a); if (a.version != 1 || a.marks > 6) return; for (int i = 0; i < 4; ++i) for (int k = 0; k < 5; ++k) g_vitaArcade[i][k] = a.v[i][k];
    for (int i = 0; i < 32; ++i) level.objectives[i].use3D = 0, level.objectives[i].state = OBJST_EMPTY; for (int i = 0; i < a.marks; ++i) if (a.mark[i].index < 32) { objective_t &o = level.objectives[a.mark[i].index]; o.state = (objectiveState_t)a.mark[i].state; o.use3D = 1; memcpy(o.origin, a.mark[i].at, 12); strcpy(g_vitaMarkText[a.mark[i].index], "*"); }
}
void vita_host_step(void)
{
    vita_lobby_level();
    static uint64_t gone_[32]; const link_view v = vita_link_view(); if (v.state != LINK_ROOM) return; const uint64_t now = vita_now_us(); if (vita_mp()) statsStep(v, now); else tellArcade(now);
    for (int i = 0; i < level.maxclients && i < 32; ++i)
    {
        client_t &c = svs.clients[i]; const netadr_t &a = c.header.netchan.remoteAddress; if (c.header.state < CS_CONNECTED || a.type != NA_IP || a.ip[0] != 10 || a.ip[1] != 66) { gone_[i] = 0; continue; }
        bool there = false; for (int k = 0; k < v.n; ++k) there |= v.who[k].id == a.ip[3]; if (there) { gone_[i] = 0; continue; } if (!gone_[i]) gone_[i] = now; else if (now - gone_[i] > 3000000) { gone_[i] = 0; printf("VITA join: player %d has left\n", i); SV_DropClient(&c, "EXE_DISCONNECTED", true, false); }
    }
}
void vita_net_leave(void) // from any thread
{
    if (!vita_link_on()) return; vita_link_room("", 0, false, false); for (int i = 0; i < 50 && vita_link_view().state == LINK_ROOM; ++i) sceKernelDelayThread(10000); printf("VITA join: out of the room\n");
}
