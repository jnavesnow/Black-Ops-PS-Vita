// vita/cgame.cpp: the original's client side as far as the sound needs it. The engine runs as a server with its own player; here that player gets what a client would work out: the things around with their state,
// their events (CG_EntityEvent), their loops, the zombies' steps and voices from their animations, and the game's own client scripts (clientscripts/*.csc: music, rooms, ambience, the zombies' sounds).
// All of it after each engine step on the server's thread; the sound engine's own frame (listener, volumes, walls) 60 times a second on core 2.
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server_mp/sv_snapshot_mp.h>
#include <server/sv_game.h>
#include <EffectsCore/fx_system.h>
#include <cgame_mp/cg_local_mp.h>
#include <cgame_mp/cg_main_mp.h>
#include <cgame_mp/cg_ents_mp.h>
#include <cgame_mp/cg_snapshot_mp.h>
#include <cgame_mp/cg_view_mp.h>
#include <cgame_mp/cg_scr_main_mp.h>
#include <cgame_mp/cg_animscripted_mp.h>
#include <cgame_mp/cg_actors_mp.h>
#include <cgame/cg_local.h>
#include <cgame/cg_event.h>
#include <cgame/cg_effects_load_obj.h>
#include <cgame/cg_sound.h>
#include <cgame/cg_scr_main.h>
#include <cgame/cg_spawn.h>
#include <cgame/cg_world.h>
#include <cgame/cg_colltree.h>
#include <cgame/cg_weapons.h>
#include <clientscript/cscr_vm.h>
#include <clientscript/cscr_stringlist.h>
#include <clientscript/cscr_variable.h>
#include <clientscript/scr_const.h>
#include <clientscript/cscr_main.h>
#include <client_mp/cl_main_mp.h>
#include <client_mp/cl_cgame_mp.h>
#include <client/client.h>
#include <cgame_mp/cg_vehicles_mp.h>
#include <cgame/cg_vehicle.h>
#include <cgame_mp/cg_servercmds_mp.h>
#include <clientscript/cscr_memorytree.h>
#include <game/g_scr_vehicle.h>
#include <cgame/cg_camera.h>
#include <sound/snd_public_async.h>
#include <sound/snd_public_async_q.h>
#include <sound/snd_bank.h>
#include <sound/snd.h>
#include <bgame/bg_misc.h>
#include <bgame/bg_weapons.h>
#include <bgame/bg_weapons_def.h>
#include <game_sp/g_sp_ext.h>
#include <qcommon/dobj_management.h>
#include <xanim/dobj.h>
#include <xanim/dobj_utils.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include <psp2/kernel/threadmgr.h>
#include <malloc.h>
#include "scene.h"
#include "sound.h"
#include "cgame.h"
#include "join.h"
#include "menu.h"
#include "fx.h"
extern "C" uint64_t vita_now_us(void); bool vita_client_begin(void); extern cg_s *cgArray; extern cgs_t *cgsArray; extern int cg_entArrayCount; void CG_ActorScript(int localClientNum, centity_s *cent); bool __cdecl Actor_IsDogSpecies(AISpecies species); void __cdecl CG_ClearEntityCollWorld(int localClientNum); extern const dvar_t *cg_loadScripts;
float g_cgameMs[2]; volatile uint64_t g_vitaStepAt; int g_vitaSoundAt; int g_vitaEventAt[4]; // the step's beginning; the moment the next sounds are to be heard, ms; when in the step (ms) each of the player's last four events was
static int s_who = -1; static bool s_past; // whose eyes these are; a killcam's time
static cg_s *C; static int s_state; // 0 not begun, 1 on, 2 cannot
static SceKernelLwMutexWork s_lock; struct Lock { Lock() { sceKernelLockLwMutex(&s_lock, 1, nullptr); } ~Lock() { sceKernelUnlockLwMutex(&s_lock, 1); } };
static snapshotEntityNumbers_t s_list; static uint8_t s_in[1024], s_turn; static uint16_t s_old[1024]; static int s_olds; enum { INST = SCRIPTINSTANCE_CLIENT };

// ---- what comes from the server in the middle of its step ----
// What the server tells this player's ears alone (CG_DeployServerCommand: 's' a sound, 'k' its end, 'q' all of them), and the last stand's look ('F').
#include "film.h"
#include "gfx.h"
#include <gfx_d3d/r_primarylights.h>
#include <qcommon/cm_trace.h>
#include <qcommon/com_bsp.h>
bool vita_mp(void); extern bool com_spCampaign;
static char s_word[32][128]; static unsigned s_wordIn, s_wordOut; void vita_client_word(const char *c) { if (!vita_mp() && *c && strchr("<.;", *c)) { vita_film_word(c); return; } /* a film */ if (*c == '2' && com_spCampaign) { extern void vita_gravity(const char *); vita_gravity(c + 1); return; } if ((strchr("skqF@SV#", *c) || (*c && strchr("A|", *c) && !vita_mp()) || (*c && com_spCampaign && (strchr("XYJU", *c) || !strncmp(c, "v hud_", 6)))) && s_wordIn - s_wordOut < 32) snprintf(s_word[s_wordIn++ % 32], 128, "%s", c); }
static void exploder(int id);
#include <stringed/stringed_hooks.h>
char *__cdecl SEH_LocalizeTextMessage(const char *pszInputBuffer, const char *pszMessageType, msgLocErrType_t errType);
static void objective(const char *r) // SP 0x00785260: a mission's objective is new or another, reached, or lost
{
    int k = 0; char t[80] = ""; if (sscanf(r, "\"%d\" \"%79[^\"]", &k, t) < 1 || k < 0 || k > 2) return; static const char *const SOUND[] = { "uin_objective_updated", "uin_objective_completed", "uin_objective_failed" }; if (k) snprintf(t, sizeof t, "%s", k == 1 ? "GAME_OBJECTIVECOMPLETED" : "GAME_OBJECTIVEFAILED");
    CG_PlaySound(0, g_me, nullptr, 0, 0, 1.0f, (unsigned)SND_FindAliasId(SOUND[k])); const char *m = SEH_LocalizeTextMessage(t, "game message", LOCMSG_SAFE); printf("VITA campaign: objective %d: %s\n", k, m); CG_GameMessage(0, m);
}
// What a mission's script or its end does to the picture and the clock: 'A' setblur, '|' startfadingblur, 'X' the time grows slower, 'Y' the sentence after a death (SP 0x00785e11), 'J' a part of the display is shown anew, 'U' the end's black (SP 0x00786210).
#include <cgame/cg_scr_sp_blur.h>
#include <win32/win_shared.h>
#include <game_sp/g_sp_level_exit.h>
#include <cgame/cg_sp_client_ext.h>
#include <cgame/cg_sp_hud.h>
#include <cgame_mp/cg_newDraw_mp.h>
static CgSPBlurState s_blur; static int s_blurClock; static int s_quote; void __cdecl Com_SetTimeScale(float);
static int blurTime(int mode) { return mode == 1 ? (int)Sys_Milliseconds() : level.time; }
// The picture filters of the client scripts (clientscripts/_filter.csc): the engine keeps what they ask for, the renderer has its own program for each (gfxfilter.h). The sun of a lens flare is looked for with a line from the eye.
void vita_filters(SceneFilter &f, const float *eye)
{
    memset(&f, 0, sizeof f); f.mat = f.over = -1; if (vita_mp() || !com_spCampaign || !C) return; static const struct { const char *name; int kind; } K[] = { { "pentagon_fullscreen", GF_OPEN }, { "helmet", GF_HELMET }, { "pentagon_multicam1", GF_CAM1 }, { "pentagon_multicam2", GF_CAM2 }, { "hazmat", GF_MASK }, { "frost", GF_FROST }, { "binoculars", GF_GLASSES }, { "pentagon_bulgeblur", GF_BULGE } }; int flares = 0; static const Material *said[8]; static float seen[2];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 16; ++j) if (C->genericFilterPassEnabled[i][j] && C->genericFilterPassMaterial[i][j])
    {
        const Material *m = C->genericFilterPassMaterial[i][j]; const char *n = m->info.name; const float *p = C->genericFilterPassParam[i][j]; for (const Material *&q : said) { if (q == m) break; if (!q) { q = m; printf("VITA filter: %s, %.2f %.2f %.2f\n", n, p[0], p[1], p[2]); break; } }
        if (strncmp(n, "generic_filter_", 15)) continue; n += 15; if (!strcmp(n, "superflare"))
        {
            if (flares == 2) continue; auto &o = f.flare[flares]; float to[3] = { p[0], p[1], p[2] }; if (!to[0] && !to[1] && !to[2]) { const ComPrimaryLight *l = Com_GetPrimaryLight(1); if (!l) continue; for (int k = 0; k < 3; ++k) to[k] = eye[k] + 10000 * l->dir[k]; }
            trace_t t = {}; col_context_t ctx; const float none[3] = {}; CM_BoxTrace(&t, eye, to, none, none, 0x2001, &ctx); float &q = seen[flares]; q += ((t.fraction >= 1 || t.sflags & 4 ? 1 : 0) - q) * 0.3f; o.quads = C->genericFilterPassQuads[i][j]; for (int k = 0; k < 3; ++k) o.at[k] = to[k]; o.strength = p[4] * q; ++flares; continue;
        }
        for (const auto &k : K) if (!strcmp(n, k.name)) { f.kind = k.kind; f.mat = gfxFlat(m->info.name); for (int c = 0; c < 3; ++c) f.p[c] = p[c]; }
    }
    for (int i = 0; i < 3; ++i) if (C->genericOverlayEnabled[i] && C->genericOverlayMaterial[i]) { const char *n = C->genericOverlayMaterial[i]->info.name; f.over = gfxFlat(n); f.overBy = strstr(n, "hazmat") ? C->genericOverlayParam[i][0] : 1; static int was = -2; if (was != f.over) was = f.over, printf("VITA filter: %s over it\n", n); }
}
float vita_blur(void) { if (level.time < s_blurClock) CG_SP_ResetBlur(&s_blur), s_quote = 0; /* started again, or a checkpoint */ s_blurClock = level.time; return CG_SP_UpdateBlur(&s_blur, blurTime(s_blur.timeMode)); }
void vita_time_lerp(void) { if (!com_spCampaign) return; CgSPClientExt *e = CG_SP_GetClientExt(0); if (!e->timeScaleLerpStart) return; const int now = (int)Sys_Milliseconds(); if (now <= e->timeScaleLerpStart) return; if (g_reloading && !g_reloading->current.integer) { e->timeScaleLerpStart = 0; return; } /* the level is back */ const bool end = now >= e->timeScaleLerpEnd && s_quote; CG_SP_UpdateTimeScaleLerp(0); if (end) CG_SP_ScreenFade(0, 0, 0, 0, 255, now, 500, false); /* cg_deathScreenFadeOutTime */ }
// The level's first picture, and each time a checkpoint brings it back: half a second of black, then the picture comes (CL_FirstSnapshot, SP 0x00516F20). The original has begun its display anew by then: nothing is left of the slow end, its blur, its sentence and its black.
void vita_level_first(void)
{
    if (!com_spCampaign) return; CG_SP_ResetBlur(&s_blur); s_quote = 0; CG_SP_GetClientExt(0)->timeScaleLerpStart = 0; Com_SetTimeScale(1); Dvar_SetStringByName("ui_deadquote", (char *)""); CG_SP_ScreenFadeIn(0, 500, 750);
}
static void changes(char w, const char *r)
{
    if (w == 'A') { int ms = 0, mode = 0, first = 0; float wide = 0; sscanf(r, "%d %f %d %d", &ms, &wide, &mode, &first); if (!ms && wide <= 0 && !mode && !first) CG_SP_ResetBlur(&s_blur); else CG_SP_SetBlur(&s_blur, blurTime(mode), ms, wide, mode, first, s_blur.radius); static int said; if (said < 40) ++said, printf("VITA picture: blur %.1f in %d ms\n", wide, ms); }
    else if (w == '|') { int ms = 0; float wide = 0; sscanf(r, "%d %f", &ms, &wide); CG_SP_StartFadingBlur(&s_blur, level.time, ms, wide); }
    else if (w == 'X') { int ms = 0; float a = 1, b = 1; sscanf(r, "%d %f %f", &ms, &a, &b); CgSPClientExt *e = CG_SP_GetClientExt(0); const int now = (int)Sys_Milliseconds(); e->timeScaleLerpFrom = a; e->timeScaleLerpTo = b; e->timeScaleLerpEnd = now + ms; e->timeScaleLerpStart = now; }
    else if (w == 'Y') { char t[96] = ""; int on = 0; sscanf(r, "%d %95s", &on, t); s_quote = on ? level.time : 0; Dvar_SetStringByName("ui_deadquote", (char *)(on ? t : "")); if (on) vita_vision("death", 2000); /* cg_deathScreenFadeInTime */ printf("VITA campaign: failed, \"%s\"\n", t); }
    else if (w == 'J') CG_MenuShowNotify(0, atoi(*r == '"' ? r + 1 : r));
    else if (w == 'U') { float a = 0; int from = 0, ms = 0; sscanf(r, "%f %d %d", &a, &from, &ms); CG_SP_ScreenFade(0, 0, 0, 0, (int)(a * 255), (int)Sys_Milliseconds() + from, ms, false); }
    else { char n[48] = "", t[48] = ""; if (sscanf(r, "%47s %47s", n, t) == 2 && !strcmp(n, "hud_missionFailed")) Dvar_SetFromStringByName(n, t); }
}
bool vita_dead_quote(const rectDef_s *box, Font_s *font, float dx, float dy, float scale, const float *color, int style) // the page "deadscreen": ownerdraw 97 of the campaign's program (SP 0x007762a0)
{
    if (!s_quote || s_quote >= level.time) return true; const char *t = Dvar_GetString("ui_deadquote"); if (!*t) return true; float c[4]; memcpy(c, color, sizeof c); const int since = level.time - s_quote, ms = hud_deathQuoteFadeTime->current.integer; c[3] = since > ms ? 1 : (float)since / ms;
    rectDef_s text; UI_DrawWrappedText(&scrPlaceView[0], SEH_LocalizeTextMessage(*t == '@' ? t + 1 : t, "game message", LOCMSG_SAFE), box, font, box->x + dx, box->y + dy, scale, c, style, 1, &text); return true;
}
static void words(void)
{
    for (; s_wordOut != s_wordIn; ++s_wordOut)
    {
        const char *c = s_word[s_wordOut % 32], *r = c[1] ? c + 2 : ""; if (*c == '@') { exploder(atoi(r)); continue; } if (*c == 'S') { char *__cdecl UI_SafeTranslateString(const char *); CG_GameMessage(0, va("^7%s", UI_SafeTranslateString("EXE_CHECKPOINT_REACHED"))); continue; } /* SP 0x00785510 */ if (*c == 'V') { objective(r); continue; } if (*c == '#') { vita_rope_word(c); continue; } if (strchr("A|XYJUv", *c)) { changes(*c, r); continue; } const unsigned id = strtoul(r, nullptr, 10); if (*r == '-') { const int k = atoi(r); if (*c == 's') CG_PlaySound(0, g_me, nullptr, 0, 0, 1.0f, (unsigned)k); else if (*c == 'k') CG_StopSoundAlias(0, g_me, (unsigned)k); continue; }
        if (*c == 's') CG_PlaySound(0, g_me, nullptr, 0, 0, 1.0f, id); else if (*c == 'k') CG_StopSoundAlias(0, g_me, id); else if (*c == 'q') { if (atof(r) < 1.52879e-05) SND_FadeOut(); else SND_FadeIn(); }
        else { char n[64] = ""; int ms = 0; if (*r == '"' ? sscanf(r, "\"%63[^\"]\" %d", n, &ms) >= 1 : sscanf(r, "%63s %d", n, &ms) >= 1) vita_vision_last(n, ms); }
    }
}
struct Told { char system[24], state[64]; }; static Told s_told[64]; static unsigned s_tolds, s_heard;
const char *vita_hud_words(unsigned int index);
// What the server has told the player's side and still holds: the state of each system (music, ambience, lights), each notice, the effects that burn. A checkpoint keeps it; when it
// comes back only what differs is said again. (The original writes the client scripts' whole machine into the file; here it goes on running, as it is.)
static Told s_kept[160]; static int s_keptN; static Told s_saved[160]; static int s_savedN; static volatile bool s_return, s_anew; static bool s_first = true; int g_vitaClockLost;
static bool notice(const Told &t) { return !strcasecmp(t.system, "levelNotify"); }
static bool burns(const Told &t) { return !strcmp(t.system, "@"); }
static void drop(int i) { memmove(s_kept + i, s_kept + i + 1, (--s_keptN - i) * sizeof(Told)); }
static void kept(const Told &t)
{
    for (int i = 0; i < s_keptN; ++i) if (!strcasecmp(s_kept[i].system, t.system) && ((!notice(t) && !burns(t)) || !strcmp(s_kept[i].state, t.state))) { drop(i); break; }
    if (s_keptN == 160) { int i = 0; while (i < 159 && !notice(s_kept[i])) ++i; drop(i); } s_kept[s_keptN++] = t;
}
void vita_look_side(void (*io)(void *, int, int), bool saving); void vita_client_journal(void (*io)(void *, int, int), bool saving) { vita_look_side(io, saving); if (saving) { io(&s_keptN, 4, 0); io(s_kept, sizeof s_kept, 0); vita_ropes_side(io); return; } io(&s_savedN, 4, 0); io(s_saved, sizeof s_saved, 0); vita_ropes_side(io); s_return = true; }
void vita_cgame_event(int system, const char *state) { if (s_tolds - s_heard >= 64) return; Told &t = s_told[s_tolds++ % 64]; char words[1024]; snprintf(words, sizeof words, "%s", vita_hud_words(system + 1538)); snprintf(t.system, sizeof t.system, "%s", Info_ValueForKey(words, "n")); snprintf(t.state, sizeof t.state, "%s", state); kept(t); }
struct Note { uint16_t ent, name; float at; }; static Note s_note[256]; static int s_notes; int g_vitaNoteEnt = -1; enum { GUN = 0xffff };
static bool wanted(unsigned name) // the notes that are heard: steps, voices of the dogs, sounds by name
{
    static uint8_t known[65536 / 4]; const int at = name >> 2 & 0x3fff, sh = (name & 3) * 2; int k = known[at] >> sh & 3; if (!k) { const char *n = SL_ConvertToString(name, SCRIPTINSTANCE_SERVER); k = !strncasecmp(n, "footstep_", 9) || !strncasecmp(n, "dogstep_", 8) || !strncasecmp(n, "sound_", 6) || !strncasecmp(n, "sndnt#", 6) ? 2 : 1; known[at] |= k << sh; } return k == 2;
}
void vita_anim_note(unsigned name, float frac) { if (s_state != 1 || g_vitaNoteEnt < 0 || s_notes >= 256 || !name || (g_vitaNoteEnt != GUN && !wanted(name))) return; s_note[s_notes++] = { (uint16_t)g_vitaNoteEnt, (uint16_t)name, frac }; }
bool vita_tag_place(int ent, const char *tag, float *to) { if ((unsigned)ent >= 1024 || !g_entities[ent].r.inuse) return false; const unsigned t = SL_FindString(tag, SCRIPTINSTANCE_SERVER); return t && G_DObjGetWorldTagPos(&g_entities[ent], t, to); } // playsoundontag: the server's bones are the only ones here

void vita_flame_step(int me, int time); void vita_flame_open(void);
bool vita_fx_bone(unsigned int thing, int bone, orientation_t *o); bool vita_tag_matrix(int ent, unsigned tag, float (*to)[3]) { if (g_killCam.on && (unsigned)ent < 1024) { const DObj *d = Com_GetServerDObj(ent); unsigned char b = 255; orientation_t o; if (!d || !DObjGetBoneIndex(d, tag, &b, -1) || !vita_fx_bone(ent, b, &o)) return false; memcpy(to, o.axis, 36); memcpy(to[3], o.origin, 12); return true; } return (unsigned)ent < 1024 && g_entities[ent].r.inuse && Com_GetServerDObj(ent) && G_DObjGetWorldTagMatrix(&g_entities[ent], tag, to); }

// ---- the scripts ----
// their commands that only a picture would show: nothing behind them yet
static void quietNone() {} static void quietZero() { Scr_AddInt(0, SCRIPTINSTANCE_CLIENT); } static void quietOne() { Scr_AddInt(1, SCRIPTINSTANCE_CLIENT); } static void quietFalse() { Scr_AddBool(false, SCRIPTINSTANCE_CLIENT); } static void quietSelf(scr_entref_t) {}
bool vita_mp(void); void __cdecl BG_InitFire(); void __cdecl CG_UpdateFire(int); void __cdecl CG_GenerateFireSounds(int); uint8_t g_film[1024]; SceneCam g_cam;
static void realDvar() { const char *n = Scr_GetString(0, SCRIPTINSTANCE_CLIENT); const dvar_s *d = Dvar_FindVar(n); if (d) Dvar_SetFromStringByName(n, (char *)Scr_GetString(1, SCRIPTINSTANCE_CLIENT)); } // only what this program knows
static void realVision() { const int n = Scr_GetNumParam(SCRIPTINSTANCE_CLIENT); if (n > 1 && !Scr_GetInt(0, SCRIPTINSTANCE_CLIENT)) vita_vision(Scr_GetString(1, SCRIPTINSTANCE_CLIENT), n > 2 ? (int)(Scr_GetFloat(2, SCRIPTINSTANCE_CLIENT) * 1000) : 1000); }
SceneVec g_vec[SCENE_VECS]; volatile int g_vecs;
static void vecSet(scr_entref_t e, int first) // mapshaderconstant(<client>, <number>, <name>, ...), setshaderconstant(<client>, <number>, ...)
{
    const int n = Scr_GetNumParam(SCRIPTINSTANCE_CLIENT), k = n > 1 ? Scr_GetInt(1, SCRIPTINSTANCE_CLIENT) : -1; if (e.classnum || k < 0 || k > 1 || !com_spCampaign) return; int i = 0; while (i < g_vecs && g_vec[i].ent != e.entnum) ++i; if (i == SCENE_VECS) return; SceneVec &v = g_vec[i]; if (i == g_vecs) memset(&v, 0, sizeof v), v.ent = e.entnum;
    for (int j = 0; j < 4; ++j) v.v[k][j] = first + j < n ? Scr_GetFloat(first + j, SCRIPTINSTANCE_CLIENT) : 0; __sync_synchronize(); if (i == g_vecs) g_vecs = i + 1;
}
static void realMap(scr_entref_t e) { vecSet(e, 3); }
static void realConstant(scr_entref_t e) { vecSet(e, 2); if (Scr_GetNumParam(SCRIPTINSTANCE_CLIENT) > 2 && !Scr_GetInt(1, SCRIPTINSTANCE_CLIENT) && e.entnum < 1024) g_film[e.entnum] = (int)Scr_GetFloat(2, SCRIPTINSTANCE_CLIENT) & 63; } // setshaderconstant: number 0 is the film a screen shows
static void camera(void) // CG_CalcExtraCamEntityViewValues
{
    if (vita_mp()) { if (!CG_ExtraCamIsActive(0)) { g_cam.on = false; return; } for (int k = 0; k < 3; ++k) g_cam.org[k] = C->extraCamOrigin[k], g_cam.ang[k] = C->extraCamAngles[k]; g_cam.fov = cg_fovExtraCam->current.value; if (!g_cam.on) printf("VITA client: the camera spike looks from %.0f %.0f %.0f, %.0f %.0f, %.0f wide\n", (float)g_cam.org[0], (float)g_cam.org[1], (float)g_cam.org[2], (float)g_cam.ang[0], (float)g_cam.ang[1], (float)g_cam.fov); __sync_synchronize(); g_cam.on = true; return; }
    const int n = C->extraCamEntity; if (n == 1023 || (n >= 1024 && !cg_fakeEntitiesInuseArray[n - 1024]) || (n < 1024 && !g_entities[n].r.inuse)) { g_cam.on = false; return; } const float *o = n < 1024 ? g_entities[n].r.currentOrigin : cg_fakeEntitiesArray[n - 1024].cent.pose.origin, *a = n < 1024 ? g_entities[n].r.currentAngles : cg_fakeEntitiesArray[n - 1024].cent.pose.angles; for (int k = 0; k < 3; ++k) g_cam.org[k] = o[k], g_cam.ang[k] = a[k]; g_cam.fov = C->cameraData.extraCamFov; if (!g_cam.on) printf("VITA client: the camera is thing %d at %.0f %.0f %.0f, looks %.0f %.0f, %.0f wide\n", n, o[0], o[1], o[2], a[0], a[1], (float)g_cam.fov); __sync_synchronize(); g_cam.on = true;
}
static const struct { const char *name; void (*f)(); } s_quiet[] = { { "createdynentandlaunch", quietNone }, { "earthquake", quietNone },
    { "setvolfog", quietNone }, { "setvolfogforclient", quietNone }, { "setwaterfog", quietNone }, { "visionsetnaked", realVision }, { "visionsetdamage", quietNone }, { "visionsetunderwater", quietNone }, { "print3d", quietNone }, { "playrumbleonposition", quietNone }, { "precacherumble", quietNone }, { "setclientdvar", realDvar } };
static const char *const s_quietSelf[] = { "earthquake", "shellshock", "setblur", "playrumbleonentity", "playrumblelooponentity", "stoprumble", "mapshaderconstant", "linktocamera", "useweaponhidetags" };
void (*vita_quiet_function(const char **name, int *type))() { for (const auto &q : s_quiet) if (!strcmp(*name, q.name)) { *name = q.name; *type = 0; return q.f; } return nullptr; }
void (*vita_quiet_method(const char **name, int *type))(scr_entref_t) { if (!strcmp(*name, "setshaderconstant")) { *type = 0; return realConstant; } if (!strcmp(*name, "mapshaderconstant")) { *type = 0; return realMap; } static const char *const ANIM[] = { "useanimtree", "setanim", "setanimlimited", "setanimrestart", "setanimlimitedrestart", "setanimknob", "setanimknoblimited", "setanimknobrestart", "setanimknoblimitedrestart", "setanimknoball", "setanimknoballlimited", "setanimknoballrestart", "setanimknoballlimitedrestart", "setflaggedanim", "setflaggedanimrestart", "setflaggedanimknob", "setflaggedanimknobrestart", "clearanim", "clearanimlimited", "setanimtime" }; if (vita_mp()) for (const char *q : ANIM) if (!strcmp(*name, q)) { *name = q; *type = 0; return quietSelf; } /* faces, ceiling fans: models that move at the player's side alone, there are none */ for (const char *q : s_quietSelf) if (!strcmp(*name, q)) { *name = q; *type = 0; return quietSelf; } return nullptr; }
extern XModel *cached_models[512]; static void models(void) { memcpy(cgsArray->gameModels, cached_models, sizeof cgsArray->gameModels); } // the same numbers on both sides
static void run(int func, int params) { if (!func) return; Scr_FreeThread(Scr_ExecThread(SCRIPTINSTANCE_CLIENT, func, params), SCRIPTINSTANCE_CLIENT); }
static void runEnt(centity_s *c, int func, int params) { if (!func) return; Scr_FreeThread(CScr_ExecEntThread(c, func, params), SCRIPTINSTANCE_CLIENT); }
static bool begin(void)
{
    const uint64_t t0 = vita_now_us(); if (!vita_client_begin()) return false; C = cgArray; if (!C || !vita_sound_there()) return false;
    // the engine has made these with the level (CG_AllocateClientMemory); a second copy only where it has not
    if (!cg_fakeEntitiesArray) cg_fakeEntitiesArray = (fake_centity_s *)calloc(512, sizeof(fake_centity_s)); if (!cg_entitiesArray[0]) cg_entitiesArray[0] = (centity_s *)calloc(cg_entArrayCount, sizeof(centity_s)); if (!cg_entityOriginArray[0]) cg_entityOriginArray[0] = (float (*)[3])calloc(1536, 12); if (!cg_destructibles[0]) cg_destructibles[0] = (Destructible *)calloc(VITA_CG_DESTRUCTIBLES, sizeof(Destructible));
    if (!cg_fakeEntitiesArray || !cg_entitiesArray[0] || !cg_entityOriginArray[0] || !cg_destructibles[0]) { printf("VITA client: no memory\n"); return false; }
    void __cdecl CG_InitDestructibles(int); CG_InitDestructibles(0); /* an empty place is number 1023, not 0 */ sceKernelCreateLwMutex(&s_lock, "client", 2 /* the same thread may take it again */, 0, nullptr); C->clientNum = g_me; C->time = level.time; C->frametime = 50; C->extraCamEntity = 1023; CG_ClearEntityCollWorld(0); CG_RegisterSounds(); Dvar_SetBoolByName("sv_clientSideBullets", 0); // the server tells of every bullet that hits: no second trace for its sound
    void vita_no_dvars(void); vita_no_dvars();
    vita_flame_open(); static FxImpactTable none; static uint8_t entries[32][1024] __attribute__((aligned(8))); if (!vita_fx_open() || !(cgMedia.fx = CG_RegisterImpactEffects(cgsArray->mapname))) none.name = "none", none.table = (FxImpactEntry *)entries, cgMedia.fx = &none; if (vita_mp()) BG_InitFire(); // what bullets throw up; burning ground
    for (unsigned i = 1; i < 1024; ++i) cg_entitiesArray[0][i].nextState.number = i;
    models(); printf("VITA client: scripts\n"); fflush(stdout); Scr_InitSystem(SCRIPTINSTANCE_CLIENT, 1); Scr_SetLoading(1, SCRIPTINSTANCE_CLIENT); Scr_AllocGameVariable(SCRIPTINSTANCE_CLIENT); CGScr_LoadClientScriptsAndAnims(); Scr_SetLoading(0, SCRIPTINSTANCE_CLIENT);
    printf("VITA client: things of the map\n"); fflush(stdout); CG_InitEntities(0); bgs = &C->bgs; /* clocks and wind meters start to turn here and ask for the time, as in CG_Init */ CScr_LoadStructs(); CScr_LoadLevel(); Scr_AddInt(0, SCRIPTINSTANCE_CLIENT); run(cg_scr_data.localclientconnect, 1);
    printf("VITA client: on, %d ms\n", (int)((vita_now_us() - t0) / 1000)); return true;
}

static void exploder(int id) // CG_SP_ClientExploderCommand: an effect of the client's scripts begins (id) or ends (-id)
{
    if (!id || !cg_scr_sp_data.activateExploder || !cg_scr_sp_data.deactivateExploder) return; Told t = {}; strcpy(t.system, "@"); snprintf(t.state, sizeof t.state, "%d", abs(id)); if (id > 0) kept(t); else for (int i = 0; i < s_keptN; ++i) if (burns(s_kept[i]) && !strcmp(s_kept[i].state, t.state)) { drop(i); break; }
    Scr_AddInt(abs(id), SCRIPTINSTANCE_CLIENT); run(id > 0 ? cg_scr_sp_data.activateExploder : cg_scr_sp_data.deactivateExploder, 1);
}
void __cdecl CG_ClearCenterPrint(int localClientNum);
static bool has(const Told *l, int n, const Told &t) { for (int i = 0; i < n; ++i) if (!strcasecmp(l[i].system, t.system) && !strcmp(l[i].state, t.state)) return true; return false; }
static void back(void) // a checkpoint has come back: the clock went backwards, the things are what they were
{
    vita_film_word("."); s_return = false; s_anew = true; vita_fx_back(level.time); centity_s *E = cg_entitiesArray[0]; for (int i = 0; i < 1024; ++i) E[i].previousEventSequence = 0; C->predictedPlayerEntity.previousEventSequence = 0; s_heard = s_tolds; s_wordOut = s_wordIn; s_notes = 0;
    SND_StopSounds(SND_STOP_ALL); C->time = C->physicsTime = level.time; C->damageTime = 0; memset(C->viewDamage, 0, sizeof C->viewDamage); C->v_dmg_time = 0; C->cursorHintFade = 0; CG_ClearCenterPrint(0); // CG_MapRestart, as far as it is not about memory
    static Told now[160]; const int n = s_keptN; memcpy(now, s_kept, sizeof now); int said = 0; auto say = [&](const Told &t) { if (s_tolds - s_heard < 64) s_told[s_tolds++ % 64] = t, ++said; };
    for (int i = 0; i < n; ++i) if (burns(now[i]) && !has(s_saved, s_savedN, now[i])) exploder(-atoi(now[i].state)), ++said;
    for (int i = 0; i < s_savedN; ++i) if (!has(now, n, s_saved[i])) { if (burns(s_saved[i])) exploder(atoi(s_saved[i].state)), ++said; else if (!notice(s_saved[i]) || s_first) say(s_saved[i]); }
    memcpy(s_kept, s_saved, sizeof s_kept); s_keptN = s_savedN; s_first = false; if (cg_scr_data.levelnotify) { Scr_AddString((char *)"save_restore", SCRIPTINSTANCE_CLIENT); run(cg_scr_data.levelnotify, 1); } printf("VITA client: back at %d ms, %d things said again\n", level.time, said);
}
void vita_first_return(void) { s_first = true; }

// ---- the things around ----
static void spawned(centity_s *c, int func) { if (c->scriptThreaded) return; c->scriptThreaded = 1; Scr_AddInt(0, SCRIPTINSTANCE_CLIENT); runEnt(c, func, 1); }
static void take(centity_s *c, const entityState_s &e, const float *org, const float *ang, bool there) // CG_SetNextSnap, CG_ResetEntity, CG_TransitionSnapshot
{
    const int flags = c->nextState.lerp.eFlags2, use = c->currentState.useCount; const bool same = there && c->nextState.eType == e.eType && c->nextState.lerp.useCount == e.lerp.useCount; if (there) memcpy(&c->currentState, &c->nextState.lerp, sizeof c->currentState);
    if (!same)
    {
        if (there || c->scriptThreaded) { const int number = c->nextState.number; CG_ShutdownEntity(0, c, 0); CG_ClearUnion(0, c); c->nextState.number = number; }
        memcpy(&c->nextState, &e, sizeof c->nextState); memcpy(&c->currentState, &c->nextState.lerp, sizeof c->currentState); c->pose.eType = c->nextState.eType; c->pose.localClientNum = 0; c->bZombieEyes = 0; c->leftFootstep = c->rightFootstep = 0; c->flagState = c->flagIndex = 0; ((unsigned *)c)[201] &= ~16u; // its trail begins anew
        const int t = c->nextState.eType; if (t >= 21) c->previousEventSequence = 0; else if (t == ET_ACTOR || t == ET_ACTOR_CORPSE) c->previousEventSequence = use == c->nextState.lerp.useCount ? c->nextState.eventSequence : 0; else if (t == 0 || t == 4) c->previousEventSequence = c->nextState.lerp.eFlags & 0x4000 && C->time - c->nextState.lerp.u.actor.actorNum > 200 ? c->nextState.eventSequence : 0; else c->previousEventSequence = c->nextState.eventSequence;
    }
    else memcpy(&c->nextState, &e, sizeof c->nextState);
    c->nextValid = 1; for (int k = 0; k < 3; ++k) c->pose.origin[k] = org[k], c->pose.angles[k] = ang[k]; CG_UpdateClientFlags(0, c, flags, !same);
}
static void events(centity_s *c) // CG_CheckEvents, CG_CheckEntEvents
{
    entityState_s &s = c->nextState; if (s.eType == 8 || s.eType == 9) return; if (s.eType >= 21) { if (!c->previousEventSequence) c->previousEventSequence = 1, CG_EntityEvent(0, c, s.eType - 21); return; } if (!s.eventSequence) return;
    int p = c->previousEventSequence; if (p > s.eventSequence + 64) p -= 256; if (s.eventSequence - p > 4) p = s.eventSequence - 4; const int parm = s.eventParm; for (; p < s.eventSequence; ++p) { s.eventParm = s.eventParms[p & 3]; CG_EntityEvent(0, c, s.events[p & 3]); } s.eventParm = parm; c->previousEventSequence = s.eventSequence;
}
static void fakes(void) // CG_ProcessFakeEntity without a picture
{
    for (int i = 0; i < 512; ++i)
    {
        if (!cg_fakeEntitiesInuseArray[i]) continue; fake_centity_s *f = &cg_fakeEntitiesArray[i]; centity_s *c = &f->cent; if (f->flags & 4) { CG_Free(0, c->nextState.number); continue; }
        CG_UpdateFakeEntityLink(0, c); entityState_s &s = c->nextState; if (s.loopSoundId) { CG_PumpEntityLoopSound(0, c); if (s.loopSoundFade < 0 && (s.loopSoundFade += C->frametime) >= 0) s.loopSoundId = 0, s.loopSoundFade = 0; }
        if (s.eType == 0) { if (c->bIsTrigger && !c->pose.player.tag[0]) CG_LinkEntity(0, s.number), c->pose.player.tag[0] = 1; }
        else if (s.eType == 6) { CG_CalcEntityLerpPositions(0, c); if (CG_EntityLinked(0, c)) CG_LinkTransformForEntity(0, c, c->pose.origin, c->pose.angles); }
        if (cg_fakeEntitiesInuseArray[i]) spawned(c, cg_scr_data.entityspawned);
    }
}
static void notes(void) // CG_ProcessClientNote, ProcessWeaponNoteTracks
{
    for (int i = 0; i < s_notes; ++i)
    {
        const Note &n = s_note[i]; const char *name = SL_ConvertToString(n.name, SCRIPTINSTANCE_SERVER);
        if (n.ent == GUN)
        {
            if (!strcasecmp(name, "end")) continue; Scr_AddString((char *)name, SCRIPTINSTANCE_CLIENT); Scr_AddInt(0, SCRIPTINSTANCE_CLIENT); Scr_AddString((char *)"notetrack", SCRIPTINSTANCE_CLIENT); run(cg_scr_data.levelnotify, 3);
            const int w = BG_GetViewmodelWeaponIndex(&C->predictedPlayerState); if (w) PlayNoteMappedSoundAliases(0, name, BG_GetWeaponDef(w)); CG_PlayClientSoundNoteTracks(0, 0, C->predictedPlayerState.origin, name, true); continue;
        }
        centity_s *c = &cg_entitiesArray[0][n.ent]; if (!c->nextValid) continue; const int t = c->nextState.eType; const bool dog = Actor_IsDogSpecies(c->nextState.lerp.u.actor.species);
        if (t == ET_PLAYER || t == ET_ACTOR || t == ET_SCRIPTMOVER) if (!strncasecmp(name, "footstep_", 9) || (dog && !strncasecmp(name, "dogstep_", 8))) { if ((name[9] | 32) == 'l') c->leftFootstep = 1; else c->rightFootstep = 1; }
        if (dog && !strncasecmp(name, "sound_", 6) && cg_scr_data.dogSoundNotify) { Scr_AddString((char *)name, SCRIPTINSTANCE_CLIENT); CScr_AddEntity(c, 0); Scr_AddInt(0, SCRIPTINSTANCE_CLIENT); run(cg_scr_data.dogSoundNotify, 3); }
        CG_PlayClientSoundNoteTracks(0, n.ent, c->pose.origin, name, false);
    }
    s_notes = 0;
}
static void flash(const playerState_s &ps, centity_s *c) // CG_AddPlayerWeapon: the flash at the gun in the hands, where the PC does it as it draws the gun
{
    unsigned &f = ((unsigned *)c)[201]; const bool right = f >> 2 & 1, left = f >> 3 & 1; if (!right && !left) return; f &= ~12u; g_fxShot = C->time; const int w = BG_GetViewmodelWeaponIndex(&ps); if (w <= 0) return; const WeaponDef *d = BG_GetWeaponDef(w); const int gun = CG_WeaponDObjHandle(0);
    if (!d->bDualWield) { WeaponFlash(0, gun, w, 1, scr_const.tag_flash); return; } auto fires = [](int s, bool b) { return s == 6 || s == 31 || (s == 41 && b); }; if (fires(ps.weaponstate, right)) WeaponFlash(0, gun, w, 1, scr_const.tag_flash); if (fires(ps.weaponstateLeft, left)) WeaponFlash(0, gun, w, 1, scr_const.tag_flash1);
}
static void trail(centity_s *c) // CG_Missile: what a rocket, a grenade or a ray leaves behind
{
    const WeaponDef *d = BG_GetWeaponDef(c->nextState.weapon); unsigned &f = ((unsigned *)c)[201]; if (!d || f & 16 || c->nextState.lerp.u.actor.actorNum > C->time) return; f |= 16; c->fxTrailHandle = c->fxProjExplosion = 0;
    if (d->projTrailEffect) c->fxTrailHandle = CG_PlayBoltedEffect(0, d->projTrailEffect, c->nextState.number, scr_const.tag_fx); if (d->projExplosion == WEAPPROJEXP_NAPALMBLOB) c->fxProjExplosion = CG_PlayBoltedEffect(0, d->projExplosionEffect, c->nextState.number, scr_const.tag_origin); c->lastTrailTime = C->time;
}
// Cars, helicopters, planes (CG_Vehicle without the picture). The client scripts and the sounds ask the vehicle's own physics; here that is the server's, lent for as long as they run and
// never to the events (they would push the server's car a second time).
static void lend(centity_s *c, bool on) { const int t = c->nextState.eType; if (t != 12 && t != 14 && t != 16) return; const scr_vehicle_s *v = on && !s_past && !vita_joined() ? g_entities[c->nextState.number].scr_vehicle : nullptr; c->nitrousVeh = v ? v->nitrousVehicle : nullptr; }
int vita_here(const uint16_t **list) { *list = s_old; return s_state == 1 ? s_olds : 0; } // who is there in this step
static void lendAll(bool on) { for (int i = 0; i < s_olds; ++i) lend(&cg_entitiesArray[0][s_old[i]], on); }
static void vehicle(centity_s *c)
{
    const entityState_s &e = c->nextState; if (e.lerp.eFlags & 0x20) return; if (e.eType == 13) { CG_CompassUpdateVehicleInfo(0, e.number); return; } if (!CG_GetVehicleInfo(e.vehicleState.vehicleInfoIndex)) return;
    if (!c->vehicle) { c->vehicle = (cgVehicle_s *)MT_Alloc(sizeof(cgVehicle_s), 21, SCRIPTINSTANCE_SERVER); if (!c->vehicle) return; memset(c->vehicle, 0, sizeof(cgVehicle_s)); } if (c->nitrousVeh) for (int k = 0; k < 6; ++k) c->vehicle->wheelSurfType[k] = c->nitrousVeh->m_wheel_surf_types[k];
    if (e.eType == 14 || e.eType == 12) CG_UpdateVehicleSounds(0, c), CG_UpdateVehicleNotifies(0, c); if (e.eType == 14) CG_CompassUpdateVehicleInfo(0, e.number), CG_CompassUpdateVehicleOccupantInfo(0, e.number); else if (e.eType == 12) CG_CompassUpdateHelicopterInfo(0, e.number);
}
static void own(const playerState_s &ps, centity_s *c) // CG_CheckPlayerstateEvents, for the player of this Vita
{
    static int seen = -1, other, of = -1; if (of != s_who * 2 + s_past || s_anew) of = s_who * 2 + s_past, seen = ps.predictableEventSequence, other = ps.unpredictableEventSequence, s_anew = false; /* another's eyes, another time */ if (seen < 0 || ps.predictableEventSequence < seen) seen = ps.predictableEventSequence; if (ps.unpredictableEventSequence < other) other = ps.unpredictableEventSequence; if (seen < ps.predictableEventSequence - 4) seen = ps.predictableEventSequence - 4; if (other < ps.unpredictableEventSequence - 4) other = ps.unpredictableEventSequence - 4;
    static double even; const double began = g_vitaStepAt * 0.001; even += 50; if (fabs(began - even) > 60) even = began; else even += (began - even) * 0.02; // the steps without their unevenness
    const float late = vita_now_us() * 0.001 - even; static float usual; usual += (fminf(late, 50) - usual) * (late > usual ? 0.1f : 0.02f); // how long it takes until here
    static const bool shots = strstr(GetCommandLineA(), "vita_shots"); if (shots) for (int q = seen; q < ps.predictableEventSequence; ++q) if (const int e = ps.predictableEvents[q & 3]; e == EV_FIRE_WEAPON || e == EV_FIRE_WEAPON_LASTSHOT) printf("VITA shot at %d with %d (%d ms a shot), to be heard at %.0f; the step began at %.1f, evenly %.1f, takes %.1f\n", level.time - 50 + g_vitaEventAt[q & 3], ps.weapon, BG_GetWeaponDef(ps.weapon)->iFireTime, even + usual + 42 + g_vitaEventAt[q & 3], began, even, usual);
    auto go = [&](int e, int parm, int at) { g_vitaSoundAt = (int)(even + usual) + 42 + at; C->time = level.time - 50 + at; c->nextState.eventParm = parm; CG_EntityEvent(0, c, e); flash(ps, c); C->time = level.time; g_vitaSoundAt = 0; }; // the effects of a shot too begin at its own moment // each heard at its own moment in the step, whatever the step took: an even row of shots; 42 ms: the way through the mixer
    for (; seen < ps.predictableEventSequence; ++seen) go(ps.predictableEvents[seen & 3], ps.predictableEventParms[seen & 3], g_vitaEventAt[seen & 3]);
    for (; other < ps.unpredictableEventSequence; ++other) go(ps.unpredictableEvents[other & 3], ps.unpredictableEventParms[other & 3], 0);
}
SceneKillCam g_killCam;
static void gone(centity_s *c) { if (!c->nextValid) return; c->nextValid = 0; CG_ShutdownEntity(0, c, 0); CG_ClearUnion(0, c); }
// A killcam: the things as they were then, from what the server keeps for it (SV_BuildClientSnapshot).
static void past(const playerState_s &ps, const float *eye)
{
    s_list.numSnapshotEntities = 0; if (vita_joined()) return; int back = ps.deltaTime; const cachedSnapshot_t *S = SV_GetCachedSnapshot(&back); if (!S) return; float at[3] = { eye[0], eye[1], eye[2] }; playerState_s *p = (playerState_s *)&ps; SV_AddCachedEntitiesVisibleFromPoint(S->num_entities, S->first_entity, at, ps.clientNum, &s_list, p); const int d = svs.time - S->time;
    int n = 0; for (int i = 0; i < s_list.numSnapshotEntities; ++i)
    {
        entityState_s e; memcpy(&e, &svs.cachedSnapshotEntities[(s_list.snapshotEntities[i] + S->first_entity) % svs.numCachedSnapshotEntities], sizeof e); if ((unsigned)e.number >= 1024 || e.number == s_who) continue; if (e.lerp.pos.trTime) e.lerp.pos.trTime += d; if (e.lerp.apos.trTime) e.lerp.apos.trTime += d; if (e.time2) e.time2 += d; if (e.eType == 4 || !e.eType || e.eType == 82) e.lerp.u.actor.actorNum += d;
        float org[3], ang[3]; BG_EvaluateTrajectory(&e.lerp.pos, level.time, org); BG_EvaluateTrajectory(&e.lerp.apos, level.time, ang); centity_s *c = &cg_entitiesArray[0][e.number]; take(c, e, org, ang, c->nextValid); s_in[e.number] = s_turn; s_list.snapshotEntities[n++] = e.number;
    }
    s_list.numSnapshotEntities = n;
}
// Names over heads and what the crosshair is on (cg_draw_names.cpp): the players the engine has, on the host as on a Vita that joined. In a killcam they are not where they were: only the walls count then.
void __cdecl G_LocationalTrace(trace_t *results, const float *start, const float *end, int passEntityNum, int contentmask, unsigned char *priorityMap, int (__cdecl *collide_entity_func)(int, col_context_t *));
bool vita_name_head(const centity_s *c, float *at) { const int n = c->nextState.number; return !s_past && n >= 0 && n < 32 && g_entities[n].r.inuse && c->nextState.eType == ET_PLAYER && G_DObjGetWorldTagPos(&g_entities[n], scr_const.j_head, at); }
bool vita_name_seen(const float *at) { const refdef_s &r = C->refdef; float p[3] = {}; for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) p[i] += (at[k] - r.vieworg[k]) * r.viewaxis[i][k]; return p[0] > 0 && fabsf(p[1]) < p[0] * r.tanHalfFovX + 40 && fabsf(p[2]) < p[0] * r.tanHalfFovY + 40; }
void vita_name_trace(trace_t *t, const float *from, const float *to, int pass, int mask, col_context_t *context) { memset(t, 0, sizeof *t); if (s_past) CG_LocationalTrace(t, from, to, pass, mask, false, context); else G_LocationalTrace(t, from, to, pass, mask, nullptr, nullptr); }
static void killcam(void) // CG_TransitionKillcam, CG_CalcViewValues: the original's own cameras
{
    if (!vita_mp()) return; C->nextSnap->numEntities = 0; C->oldTime = C->time - 50; CG_TransitionKillcam(0); g_killCam.on = C->inKillCam; C->renderingThirdPerson = TP_OFF; bool own = false; if (C->inKillCam) { UpdateKillCamEntityCache(0); if (CG_KillCamEntityEnabled(0)) CG_UpdateKillCamEntity(C->killCamEntityType, 0), own = true; LerpKillCamView(0); own |= C->renderingThirdPerson != TP_OFF; }
    if (own) { memcpy(g_killCam.org, C->refdef.vieworg, 12); memcpy(g_killCam.ang, C->refdefViewAngles, 12); g_killCam.fov = CG_KillCamEntityEnabled(0) && C->refdef.fov_x > 1 ? C->refdef.fov_x : 65; if (!g_killCam.own) printf("VITA killcam: the camera of kind %d at %d, on %d\n", C->killCamEntityType, C->killCamEntity, C->killCamLookAtEntity); } g_killCam.own = own;
}
// The player looks out of something else: the car, a helicopter's seat, the rocket, a mounted gun (CG_UpdateCameraMode, CG_CalcViewValues).
static volatile bool s_boost; bool vita_boost_ready(void) { return s_boost; } // for the hint: only this, the vehicle itself may be gone when the display is drawn
bool g_ownBody; // the player is seen from outside
static void dead(const playerState_s &ps) // CG_OffsetThirdPersonView: a step back from the player who fell
{
    static float at[3]; const gentity_s *b = ps.corpseIndex >= 0 && ps.corpseIndex < 4 ? &g_entities[32 + ps.corpseIndex] : nullptr; float p[3]; if (b && b->r.inuse && G_DObjGetWorldTagPos(b, scr_const.j_mainroot, p)) memcpy(at, p, 12); else if (G_DObjGetWorldTagPos(&g_entities[g_me], scr_const.j_head, p)) memcpy(at, p, 12); else memcpy(at, ps.origin, 12), at[2] += 30;
    float *org = C->refdef.vieworg, *ang = C->refdefViewAngles, away[3], to[3], d[3]; for (int k = 0; k < 3; ++k) org[k] = at[k], ang[k] = ps.viewangles[k]; ang[1] = ps.stats[1]; ang[2] = 0; ang[0] = AngleNormalize180(ang[0]); if (ang[0] > 45) ang[0] = 45; AngleVectors(ang, d, nullptr, nullptr); for (int k = 0; k < 3; ++k) away[k] = org[k] + 512 * d[k];
    ang[0] *= 0.5f; ang[1] -= cg_thirdPersonAngle->current.value; AngleVectors(ang, d, nullptr, nullptr); for (int k = 0; k < 3; ++k) to[k] = org[k] - cg_thirdPersonRange->current.value * d[k] + (k == 2 ? 8 : 0); ThirdPersonViewTrace(C, org, to, 0x800811, org, true, true); for (int k = 0; k < 3; ++k) away[k] -= org[k]; ang[0] = -atan2f(away[2], fmaxf(1, sqrtf(away[0] * away[0] + away[1] * away[1]))) * 57.295776f;
}
static void remote(void)
{
    g_ownBody = false; if (!vita_mp()) g_killCam.own = false; /* a mission has no killcam that would say so at each step: whoever gets off sees through their own eyes again */
    if (!(vita_mp() || com_spCampaign) || g_killCam.on) return; playerState_s &ps = (playerState_s &)C->predictedPlayerState; const bool locked = ps.viewlocked_entNum < 1023; static int was; int mode = 0; const vehicle_info_t *info = nullptr; C->renderingThirdPerson = TP_OFF;
    if (locked && ps.eFlags & 0x4000 && ps.pm_type != 2)
    {
        centity_s *v = CG_GetEntity(0, ps.viewlocked_entNum); if (!v->nextValid) return; info = CG_GetVehicleInfo(v->nextState.vehicleState.vehicleInfoIndex); if (!info) return; if (info->remoteControl && !(ps.otherFlags & 2)) C->renderingThirdPerson = TP_FOR_MODEL;
        { const scr_vehicle_s *sv = vita_joined() ? nullptr : g_entities[ps.viewlocked_entNum].scr_vehicle; const NitrousVehicle *n = sv ? sv->nitrousVehicle : nullptr; s_boost = n && n->m_vehicle_info ? n->m_vehicle_info->boostDuration <= n->m_boost_time_pool : vita_joined(); }
        if (ps.vehiclePos >= 1 && ps.vehiclePos <= 4) mode = CAM_VEHICLE_GUNNER; else if ((C->renderingThirdPerson == TP_FOR_MODEL && (!info->type || info->type == 4 || info->type == 1) && info->cameraMode == 1) || (!ps.vehiclePos && info->thirdPersonDriver)) mode = CAM_VEHICLE_THIRDPERSON; else if (!ps.vehiclePos) mode = CAM_VEHICLE;
    }
    else if (locked && ps.eFlags & 0x300) mode = CAM_TURRET; else if (locked && ps.eFlags2 & 0x40000) mode = CAM_MISSILE;
    { static bool sat; const bool sits = ps.eFlags & 0x4000; if (sits && !sat) CG_MenuShowNotify(0, 8); sat = sits; } // the vehicle's buttons are named
    if (mode != was) { printf("VITA camera: mode %d on thing %d%s%s\n", mode, ps.viewlocked_entNum, info ? " " : "", info ? info->name : ""); if (mode) C->vehicleInitView = 1; was = mode; } const bool fell = !mode && ps.pm_type >= 9 && !(ps.otherFlags & 2); if (!mode && !fell) return; g_ownBody = fell || ps.eFlags2 & 0x10000000 || (info && info->remoteControl);
    float before[3], turn[3]; for (int k = 0; k < 3; ++k) before[k] = C->refdefViewAngles[k] = ps.viewangles[k], turn[k] = before[k] - ps.delta_angles[k], C->refdef.vieworg[k] = ps.origin[k]; CL_SetViewAngles(0, turn);
    if (fell) dead(ps); if (mode == CAM_VEHICLE) CG_CalcVehicleViewValues(0), memcpy(C->refdefViewAngles, ps.viewangles, 12); else if (mode == CAM_VEHICLE_THIRDPERSON) CG_Calc3rdPersonVehicleViewValues(0); else if (mode == CAM_MISSILE) CG_CalcMissileViewValues(0);
    if (mode == CAM_TURRET) CG_CalcTurretViewValues(0); else if (mode == CAM_VEHICLE || mode == CAM_VEHICLE_THIRDPERSON) CG_OffsetVehicleView(0, (CameraMode)mode); else if (mode == CAM_VEHICLE_GUNNER) CG_OffsetVehicleGunner(0, C);
    if (mode == CAM_MISSILE) CG_CalcMissileAngleValues(0); C->cameraData.lastCamMode = (CameraMode)mode; memcpy(C->cameraData.lastViewOrg, C->refdef.vieworg, 12); memcpy(C->cameraData.lastViewAngles, C->refdefViewAngles, 12);
    if (g_view.own && !fell && !(ps.otherFlags & 2)) for (int k = 0; k < 2; ++k) { const float d = AngleNormalize180(clients[0].viewangles[k] - turn[k]); if (d) (k ? g_view.yaw : g_view.pitch) = AngleNormalize180((k ? g_view.yaw : g_view.pitch) + d); } // the vehicle turns whoever sits in it
    memcpy(g_killCam.org, C->refdef.vieworg, 12); memcpy(g_killCam.ang, C->refdefViewAngles, 12); g_killCam.fov = CG_GetViewFov(0); if (!(g_killCam.fov > 1)) g_killCam.fov = 65; g_killCam.own = true;
}
// What the eye looks through: 2 an infrared scope, 3 the camera of a guided missile, 0 nothing; and the vision file for it.
int vita_sight(const char **look)
{
    if (!vita_mp() || !C || !C->nextSnap || !C->predictedPlayerState.weapon) return 0;
    if (CG_IsInfrared(0)) { *look = *C->visionNameInfrared ? C->visionNameInfrared : "infrared"; return 2; } if (CG_IsTvguided(0, 0)) { *look = *C->visionNameTvguided ? C->visionNameTvguided : "tvguided_mp"; return 3; } return 0;
}
// Through an infrared scope a friend's heart is seen beating (CG_Player).
static bool s_infrared;
static void heart(centity_s *c)
{
    const clientState_s &s = g_entities[c->nextState.number].client->sess.cs; const bool on = s_infrared && !(s.perks[1] & 8) && s.team && s.team == g_entities[g_me].client->sess.cs.team; if (!on) { if (c->fxHeartbeat) FX_ThroughWithEffect(0, c->fxHeartbeat, 1), c->fxHeartbeat = 0; return; } if (c->fxHeartbeat) return;
    unsigned char bone = 0; DObj *o = Com_GetServerDObj(c->nextState.number); if (o && cgMedia.infraredHeartbeat && DObjGetBoneIndex(o, SL_FindString("j_spine4", SCRIPTINSTANCE_SERVER), &bone, -1)) { c->fxHeartbeat = FX_PlayBoltedEffect(0, cgMedia.infraredHeartbeat, 0, c->nextState.number, bone); static bool told; if (!told) told = true, printf("VITA effects: a friend's heart through the infrared scope, %x\n", c->fxHeartbeat); }
}
static void step(void)
{
    models(); if (s_return) back();     const gentity_s *me = &g_entities[g_me]; const playerState_s &ps = me->client->ps; C->time = C->physicsTime = level.time; C->frametime = 50; C->frameInterpolation = 1; C->clientNum = g_me; C->nextSnap->serverTime = level.time; memcpy((void *)&C->predictedPlayerState, &ps, sizeof ps); memcpy((void *)&C->nextSnap->ps, &ps, sizeof ps);
    clientInfo_t &ci = C->bgs.clientinfo[g_me]; ci.infoValid = 1; ci.clientNum = g_me; ci.team = me->client->sess.cs.team; float eye[3] = { ps.origin[0], ps.origin[1], ps.origin[2] + ps.viewHeightCurrent }; memcpy(C->refdef.vieworg, eye, 12); AnglesToAxis(ps.viewangles, C->refdef.viewaxis); for (int k = 0; k < 3; ++k) C->refdefViewAngles[k] = ps.viewangles[k];
    centity_s *E = cg_entitiesArray[0]; { const int who = ps.otherFlags & 2 ? ps.clientNum : g_me; const bool then = vita_mp() && ps.deltaTime && !vita_joined(); if (who != s_who || then != s_past) { if (s_who >= 0) gone(&E[s_who]); gone(&E[who]); if (then != s_past) { for (int i = 0; i < s_olds; ++i) gone(&E[s_old[i]]); s_olds = 0; } s_who = who; s_past = then; } } // other eyes, another time
    centity_s *mine = &E[s_who], *view = &C->predictedPlayerEntity; for (centity_s *c : { mine, view }) { memcpy(&c->currentState, &c->nextState.lerp, sizeof c->currentState); const int seq = c->nextState.eventSequence; BG_PlayerStateToEntityState(&C->predictedPlayerState, &c->nextState, 0, 0); c->nextState.eventSequence = seq; c->nextState.number = s_who; c->pose.eType = 1; c->pose.localClientNum = 0; c->nextValid = 1; memcpy(c->pose.origin, ps.origin, 12); for (int k = 0; k < 3; ++k) c->pose.angles[k] = k == 1 ? ps.viewangles[1] : 0; }
    // who is there
    ++s_turn; if (!s_turn) memset(s_in, 0, sizeof s_in), s_turn = 1; s_list.numSnapshotEntities = 0; if (s_past) past(ps, eye); else if (vita_joined()) s_list.numSnapshotEntities = vita_join_list(s_list.snapshotEntities, 1024); else SV_AddEntitiesVisibleFromPoint(eye, ps.clientNum, &s_list);
    if (!s_past) for (int i = 0; i < s_list.numSnapshotEntities; ++i) { const int n = s_list.snapshotEntities[i]; if (n < 0 || n == s_who || n >= 1024) continue; const bool there = E[n].nextValid; take(&E[n], g_entities[n].s, g_entities[n].r.currentOrigin, g_entities[n].r.currentAngles, there); s_in[n] = s_turn; }
    for (int i = 0; i < s_olds; ++i) { centity_s *c = &E[s_old[i]]; if (s_in[s_old[i]] != s_turn) gone(c); }
    s_olds = 0; for (int i = 0; i < s_list.numSnapshotEntities; ++i) if (const int n = s_list.snapshotEntities[i]; n >= 0 && n != s_who && n < 1024) s_old[s_olds++] = n; killcam(); { snapshot_s &q = *C->nextSnap; q.numEntities = 0; for (int i = 0; i < s_olds; ++i) if (E[s_old[i]].nextState.eType == ET_PLAYER || E[s_old[i]].nextState.eType == ET_VEHICLE) q.entities[q.numEntities++].number = s_old[i]; } /* for the small map and the names over heads: who is in sight; they read no more than the number */ remote();
    lendAll(true); words(); // what the server told the scripts
    for (; s_heard != s_tolds; ++s_heard) if (cg_scr_data.clientsysstatechange) { Told &t = s_told[s_heard % 64]; Scr_AddString(t.state, SCRIPTINSTANCE_CLIENT); Scr_AddString(t.system, SCRIPTINSTANCE_CLIENT); Scr_AddInt(0, SCRIPTINSTANCE_CLIENT); run(cg_scr_data.clientsysstatechange, 3); }
    spawned(mine, cg_scr_data.playerspawned); view->scriptThreaded = mine->scriptThreaded; notes(); lendAll(false); own(ps, view);
    s_infrared = vita_mp() && CG_IsInfrared(0);
    for (int i = 0; i < s_olds; ++i)
    {
        centity_s *c = &E[s_old[i]]; if (!c->nextValid) continue; const int t = c->nextState.eType; if (t == 12 || t == 13 || t == 14 || t == 16) lend(c, true), vehicle(c);
        if (t == ET_ACTOR || t == ET_ACTOR_CORPSE) { CG_ActorScript(0, c); CG_SP_DoAIFootsteps(0, c); } else if (t < 21 && t != 8 && t != 9) spawned(c, t == ET_PLAYER ? cg_scr_data.playerspawned : cg_scr_data.entityspawned); if (t == ET_PLAYER && vita_mp() && !s_past && g_entities[c->nextState.number].client) heart(c);
        if (t == ET_SCRIPTMOVER) CG_SP_DoAIFootsteps(0, c); if (c->bClientFlagsNeedProcessing) CG_ClientFlagCallback(0, c); if (c->nextState.loopSoundId) CG_PumpEntityLoopSound(0, c);
        if (t == ET_FX || t == ET_LOOP_FX) { if (c->pose.eTypeUnion != t) CG_UpdatePoseUnion(0, c); if (t == ET_FX) CG_Fx(0, c); else CG_LoopFx(0, c); }
        if (t == ET_MISSILE && !(c->nextState.lerp.eFlags & 0x20)) { trail(c); const WeaponDef *d = BG_GetWeaponDef(c->nextState.weapon); if (d && d->projectileSound && *d->projectileSound) CG_PlaySound(0, c->nextState.number, c->pose.origin, 0, 0, 1.0f, SND_FindAliasId((char *)d->projectileSound)); }
        lend(c, false); events(c);
    }
    lendAll(true); vita_flame_step(g_me, C->time); fakes(); CG_DoTouchTriggers(mine, 0);
    memcpy(cg_level.currentTriggerList, cg_level.pendingTriggerList, 12 * cg_level.pendingTriggerListSize); cg_level.currentTriggerListSize = cg_level.pendingTriggerListSize; cg_level.pendingTriggerListSize = 0; if (cg_level.currentTriggerListSize) { int more; do { more = CG_NotifyTriggers(); Scr_RunCurrentThreads(SCRIPTINSTANCE_CLIENT); } while (more); }
    Scr_IncTime(SCRIPTINSTANCE_CLIENT); lendAll(false); vita_fx_step(); if (vita_mp()) CG_UpdateFire(0), CG_GenerateFireSounds(0); CG_SndUpdateFire(); { void __cdecl CG_CheckBattleChatter(); CG_CheckBattleChatter(); } /* a call-out in two parts: the second follows the first */ camera();
    if (snd_command *cmd = SND_GetNewCommand()) { cmd->type = SND_COMMAND_UPDATE_LOOPS; SND_CommandPush(cmd); }
}

// ---- the sound engine's frame, SCR_UpdateFrame and CG_DrawActiveFrame ----
static SceUID s_wake; static int s_frames; static float s_ms[2];
void vita_engine_thread(void);
static int frames(SceSize, void *)
{
    vita_engine_thread();
    for (;;)
    {
        vita_volumes_step(); static int place = -1, level = -1; if (level >= 0 && place >= 0) { const int p = Dvar_GetInt("snd_menu_speaker_setup") == 2, l = Dvar_GetInt("snd_menu_listen_level"); if (p != place && place == g_soundPlace) place = g_soundPlace = p; if (l != level && level == g_soundLevel) level = g_soundLevel = l; } // changed in the game's own menu
        if (place != g_soundPlace) place = g_soundPlace, Dvar_SetIntByName("snd_menu_speaker_setup", place ? 2 : 0); if (level != g_soundLevel) level = g_soundLevel, Dvar_SetIntByName("snd_menu_listen_level", level);
        const uint64_t t0 = vita_now_us(); float at[3], axis[3][3], angles[3] = { g_view.pitch, g_view.yaw, 0 };
        {
            Lock l; const playerState_s &ps = C->predictedPlayerState; if (!g_view.own) angles[0] = ps.viewangles[0], angles[1] = ps.viewangles[1]; memcpy(at, C->refdef.vieworg, 12); AnglesToAxis(angles, axis);
            SND_BeginFrame(CG_IsMature(), vita_paused(), 1, C->time, 0); CG_SndUpdateAutoSim(); SND_SetListener(0, 0, C->bgs.clientinfo[g_me].team, at, axis); SND_SetSnapshot(SND_SNAPSHOT_ADS, ps.fWeaponPosFrac > 0.1f ? "ads" : "default", 0, 1); SND_SetSnapshot(SND_SNAPSHOT_MENU, "default", 0, 1); SND_NotifyPump(); if (!g_front) vita_fx_sounds();
        }
        const uint64_t t1 = vita_now_us(); SND_Update(); const uint64_t t2 = vita_now_us(); s_ms[0] += (t1 - t0) * 0.001f; s_ms[1] += (t2 - t1) * 0.001f; ++s_frames; if (t2 - t0 < 15000) { SceUInt wait = 16667 - (t2 - t0); sceKernelWaitSema(s_wake, 1, &wait); } else sceKernelDelayThread(2000); // a step has ended: its sounds at once
    }
}
// The multiplayer game's main menu: the sounds of the menus alone, no level around them.
void vita_front_sound(void)
{
    if (s_state || !vita_sound_there()) return; C = cgArray; s_state = 2; sceKernelCreateLwMutex(&s_lock, "client", 2, 0, nullptr); CG_RegisterSounds(); s_wake = sceKernelCreateSema("a step", 0, 0, 1, nullptr); const SceUID t = sceKernelCreateThread("sound frame", frames, 0x10000100 - 10, 128 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (t >= 0) sceKernelStartThread(t, 0, nullptr); printf("VITA front: sound on\n");
}
void vita_cgame_step(void)
{
    if (s_state == 2 || !vita_sound_there() || level.time < 200) return; const uint64_t t0 = vita_now_us(); const auto was = bgs;
    if (!s_state)
    {
        s_state = 2; const bool on = begin(); bgs = was; if (!on) { printf("VITA client: off\n"); return; } s_state = 1; s_wake = sceKernelCreateSema("a step", 0, 0, 1, nullptr); const SceUID t = sceKernelCreateThread("sound frame", frames, 0x10000100 - 10, 128 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (t >= 0) sceKernelStartThread(t, 0, nullptr); else printf("VITA client: no thread %08x\n", t);
    }
    { Lock l; bgs = &C->bgs; vita_loose_step(); step(); } bgs = was; sceKernelSignalSema(s_wake, 1); g_cgameMs[0] += (vita_now_us() - t0) * 0.001f; ++g_cgameMs[1];
}
int vita_client_own(ClientOwn *to, int max)
{
    if (s_state != 1) return -1; int n = 0;
    for (int i = 0; i < 512 && n < max; ++i)
    {
        if (!cg_fakeEntitiesInuseArray[i]) continue; const fake_centity_s *f = &cg_fakeEntitiesArray[i]; if (f->flags & 4) continue; const centity_s *c = &f->cent; const entityState_s &e = c->nextState; ClientOwn &o = to[n]; o.slot = i; o.light = 0;
        if (e.eType == ET_PRIMARY_LIGHT) { float k[4]; Byte4UnpackRgba((const unsigned char *)e.lerp.u.primaryLight.colorAndExp, k); o.light = e.index.primaryLight; for (int a = 0; a < 3; ++a) o.col[a] = k[a] * e.lerp.u.primaryLight.intensity; ++n; continue; } // CG_PrimaryLight
        if (e.eType != 6 || e.solid == 0xFFFFFF || e.index.brushmodel <= 0 || e.index.brushmodel >= 512) continue; o.model = cgsArray->gameModels[e.index.brushmodel]; if (!o.model) continue; o.hidden = e.lerp.eFlags & 0x20; memcpy(o.org, c->pose.origin, 12); memcpy(o.angles, c->pose.angles, 12); ++n;
    }
    return n;
}
void vita_cgame_say(void) { if (s_state != 1) return; reelSay(); const int n = s_frames; printf("VITA client: %.2f ms a step, %d things around; sound frame %.2f + %.2f ms, %d of them\n", g_cgameMs[1] ? g_cgameMs[0] / g_cgameMs[1] : 0, s_olds, n ? s_ms[0] / n : 0, n ? s_ms[1] / n : 0, n); g_cgameMs[0] = g_cgameMs[1] = 0; s_ms[0] = s_ms[1] = 0; s_frames = 0; vita_sound_say(); }
void CG_ScriptSndLengthNotify_vita(int msec, int ent) { if ((unsigned)ent >= MAX_GENTITIES_SV) return; gentitySpExt &x = G_EntSpExt(&g_entities[ent]); if (x.soundNotifyLength < msec) x.soundNotifyLength = msec, x.soundNotifyTime = svs.time; } // the client's "sl" command, G_SP_Cmd_SoundLength_f
