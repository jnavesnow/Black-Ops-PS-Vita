// The game's own display: its menu files (ui/hud.txt, ui/hud_zombie.txt), the elements its scripts make (points, chalk marks, perks) and the hints, worked out by the original's client code
// (cg_draw_mp.cpp, cg_hudelem.cpp, ui_shared.cpp, cg_sp_hud.cpp). Its drawing commands come here instead of to Direct3D and leave as quads with the name of a material.
#include "bo1_web_prelude.h"
#include <stringed/stringed_hooks.h>
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server_mp/sv_init_mp.h>
#include <server/sv_game.h>
#include <cgame_mp/cg_local_mp.h>
#include <cgame_mp/cg_main_mp.h>
#include <cgame_mp/cg_draw_mp.h>
#include <cgame_mp/cg_newDraw_mp.h>
#include <client/cl_rank.h>
#include <cgame/cg_local.h>
#include <cgame/cg_hudelem.h>
#include <cgame/cg_drawtools.h>
#include <cgame/cg_sp_hud.h>
#include <cgame/cg_draw_indicators.h>
#include <cgame/cg_draw_reticles.h>
#include <cgame/cg_weapons.h>
#include <cgame/cg_ammocounter.h>
#include <bgame/bg_weapons_def.h>
#include <client/screen_placement.h>
#include <client/cl_main.h>
#include <client_mp/cl_main_mp.h>
#include <client_mp/cl_cgame_mp.h>
#include <client_mp/cl_scrn_mp.h>
#include <ui/ui_feeders.h>
#include <ui/ui_main.h>
#include <ui/ui_shared.h>
#include <ui/ui_utils.h>
#include <gfx_d3d/rb_backend.h>
#include <gfx_d3d/r_rendercmds.h>
#include <gfx_d3d/r_material.h>
#include <clientscript/cscr_stringlist.h>
#include <universal/dvar.h>
#include <universal/com_expressions.h>
#include <malloc.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <game_sp/g_sp_ext.h>
#include <universal/com_math_anglevectors.h>
#include "hud.h"
#include "compassfade.h"
#include "join.h"
#include "gfx.h"
#include "platform.h"
#include "menu.h"
#include <gfx_d3d/r_ui3d.h>
extern cg_s *cgArray; extern cgs_t *cgsArray; extern clientActive_t *clients; extern clientConnection_t *clientConnections; void CG_LoadHudMenu_SP(int localClientNum); void UI_RegisterDvars(); void UI_AssetCache();
char Menu_IsVisible(int localClientNum, UiContext *dc, menuDef_t *menu); void UI_DumpExpression(const char *label, const ExpressionStatement *e); void __cdecl CL_UpdateUIVisibilityBits(int localClientNum);
extern int bg_numVehicleInfos; void __cdecl CG_RegisterVehicleMaterial(__int16 index); bool vita_mp(void); float g_hudMs[2]; bool g_hudOn = true, g_hudScores; static HudList *H; static const Material *s_now; static int s_win; static int s_state; // 0 not begun, 1 on, 2 cannot
// ---- the list of drawing commands ----
static struct { alignas(8) unsigned char b[64 << 10]; int used; bool open; } s_cmd;
itemDef_s *g_vitaItem; // (ui_shared.cpp)
GfxCmdHeader *vita_hud_command(int id, int bytes) { bytes = (bytes + 3) & ~3; if (!s_cmd.open || s_cmd.used + bytes + 8 > (int)sizeof s_cmd.b) return nullptr; GfxCmdHeader *h = (GfxCmdHeader *)(s_cmd.b + s_cmd.used); s_cmd.used += bytes; h->byteCount = bytes; h->id = id; { static const bool SAY = Dvar_GetInt("vita_items"); static struct { const void *i; int id; } told[600]; static int n; if (SAY) { int k = 0; while (k < n && (told[k].i != g_vitaItem || told[k].id != id)) ++k; if (k == n && n < 600) { told[n++] = { g_vitaItem, id }; const menuDef_t *p = g_vitaItem ? g_vitaItem->parent : nullptr; printf("VITA item: %d %s / %s type %d owner %d \"%s\" at %g %g %g %g pic %s\n", id, p && p->window.name ? p->window.name : "-", g_vitaItem && g_vitaItem->window.name ? g_vitaItem->window.name : "-", g_vitaItem ? g_vitaItem->type : -1, g_vitaItem ? g_vitaItem->window.ownerDraw : -1, g_vitaItem ? g_vitaItem->dvar ? g_vitaItem->dvar : "" : "", g_vitaItem ? g_vitaItem->window.rect.x : 0, g_vitaItem ? g_vitaItem->window.rect.y : 0, g_vitaItem ? g_vitaItem->window.rect.w : 0, g_vitaItem ? g_vitaItem->window.rect.h : 0, g_vitaItem && g_vitaItem->window.background ? g_vitaItem->window.background->info.name : "-"); } } } const int w = R_UI3DStack_Top(R_GetUI3DStack()); h->ui3d = w >= 0 ? w | 128 : 0; return h; }
// ---- its quads ----
static int matOf(const Material *m)
{
    static struct { const Material *m; int k; } seen[512]; unsigned h = ((uintptr_t)m >> 4) * 2654435761u >> 23; for (int i = 0; i < 16; ++i, h = (h + 1) & 511) { if (seen[h].m == m) return seen[h].k; if (!seen[h].m) break; }
    const int k = !strcmp(m->info.name, "ui_blur") ? HUD_BLUR : !strcmp(m->info.name, "cinematic") ? HUD_FILM : gfxFlat(m->info.name); if (k < 0) printf("VITA display: no picture for %s\n", m->info.name); seen[h] = { m, k }; return k;
}
static bool s_cutOn; static float s_cut[4], s_const[4]; // what lies outside is cut off (the letters on the small map); the constant for the next picture's shader
static void quad(int k, const HudVert *o)
{
    if (!(o[0].c >> 24 | o[1].c >> 24 | o[2].c >> 24 | o[3].c >> 24) || H->quads >= HUD_QUADS) return;
    if (!H->runs || H->run[H->runs - 1].mat != k || H->run[H->runs - 1].win != s_win) { if (H->runs == HUD_RUNS) return; H->run[H->runs++] = { (int16_t)k, (uint16_t)H->quads, 0, (uint16_t)s_win }; }
    HudVert *to = H->v + 4 * H->quads; memcpy(to, o, 4 * sizeof *o);
    if (s_cutOn && o[0].y == o[1].y && o[0].x == o[3].x && o[2].x > o[0].x && o[2].y > o[0].y)
    {
        if (o[0].x >= s_cut[2] || o[2].x <= s_cut[0] || o[0].y >= s_cut[3] || o[2].y <= s_cut[1]) return; const float du = (o[2].u - o[0].u) / (o[2].x - o[0].x), dv = (o[2].v - o[0].v) / (o[2].y - o[0].y);
        for (int j = 0; j < 4; ++j) { HudVert &v = to[j]; v.x = fmaxf(s_cut[0], fminf(s_cut[2], o[j].x)); v.y = fmaxf(s_cut[1], fminf(s_cut[3], o[j].y)); v.u = o[0].u + (v.x - o[0].x) * du; v.v = o[0].v + (v.y - o[0].y) * dv; }
    }
    ++H->run[H->runs - 1].count; ++H->quads;
}
// The ring around the d-pad turns under a picture that stays (shader sw4_2d_dpadcompass): only its upper part is seen and it fades at the sides. Here the ring's eight signs are drawn one by one, faded at their corners.
static void ring(int k, const HudVert *q)
{
    static const float A[8][4] = { { 0.43f, 0, 0.57f, 0.14f }, { 0.76f, 0.12f, 0.88f, 0.25f }, { 0.86f, 0.42f, 1, 0.58f }, { 0.75f, 0.75f, 0.88f, 0.88f }, { 0.43f, 0.87f, 0.57f, 1 }, { 0.13f, 0.75f, 0.25f, 0.88f }, { 0, 0.42f, 0.14f, 0.58f }, { 0.13f, 0.13f, 0.25f, 0.25f } };
    for (const float *a : A)
    {
        HudVert o[4]; for (int j = 0; j < 4; ++j)
        {
            const float u = a[j == 1 || j == 2 ? 2 : 0], v = a[j >= 2 ? 3 : 1]; HudVert &p = o[j]; p.u = u; p.v = v; p.x = q[0].x + (q[1].x - q[0].x) * u + (q[3].x - q[0].x) * v; p.y = q[0].y + (q[1].y - q[0].y) * u + (q[3].y - q[0].y) * v;
            const float x = fmaxf(0, fminf(30.99f, (p.x - s_const[0]) / s_const[2] * 32 - 0.5f)), y = fmaxf(0, fminf(30.99f, (p.y - s_const[1]) / s_const[3] * 32 - 0.5f)); const int i = (int)x, m = (int)y; const float f = x - i, g = y - m;
            const float w = ((COMPASS_FADE[m][i] * (1 - f) + COMPASS_FADE[m][i + 1] * f) * (1 - g) + (COMPASS_FADE[m + 1][i] * (1 - f) + COMPASS_FADE[m + 1][i + 1] * f) * g) / 255; p.c = (q[0].c & 0xFFFFFF) | (uint32_t)((q[0].c >> 24) * w) << 24;
        }
        quad(k, o);
    }
}
void vita_hud_flush()
{
    const int n = tess.vertexCount / 4, k = n && s_now ? matOf(s_now) : -1; if (n && k >= 0 && H)
    {
        static const Material *s_round; if (!s_round && !strcmp(s_now->info.name, "hud_border_dpad_compass")) s_round = s_now;
        int of, from, to; float speed; const bool turns = gfxFlatTurns(k, &of, &from, &to, &speed) && of > 0, jam = !strcmp(s_now->info.name, "compass_map_flicker"); // how strong it is comes in the constant
        for (int i = 0; i < n; ++i)
        {
            const GfxVertex *q = &tess.verts[4 * i]; HudVert o[4]; for (int j = 0; j < 4; ++j) { const uint8_t *c = (const uint8_t *)&q[j].color; o[j] = { q[j].xyzw[0], q[j].xyzw[1], q[j].texCoord[0], q[j].texCoord[1], (uint32_t)(c[2] | c[1] << 8 | c[0] << 16 | c[3] << 24) }; }
            if (turns) { const float t = vita_menu_ms() * 0.001f * speed; const int at = (int)((to - from + 1) * (t - floorf(t))) + from; for (HudVert &v : o) v.u = (v.u + at) / of; } if (k == HUD_BLUR) for (HudVert &v : o) v.c = (uint32_t)(fmaxf(0, fminf(1, s_const[0])) * 255) << 24 | (uint32_t)(fmaxf(0, fminf(1, s_const[1])) * 255); if (jam) for (HudVert &v : o) v.c = (v.c & 0xFFFFFF) | (uint32_t)(fmaxf(0, fminf(1, s_const[0])) * 255) << 24;
            if (s_now == s_round && s_const[2] > 0 && s_const[3] > 0) ring(k, o); else quad(k, o);
        }
    }
    tess.vertexCount = tess.indexCount = 0;
}
static const char *s_text = ""; void vita_hud_full() { static int said; if (said++ < 5) printf("VITA display: the table of letters is full (%d points) in \"%.60s\", %s\n", tess.vertexCount, s_text, s_now ? s_now->info.name : "no picture"); }
void vita_hud_material(const Material *m) { if (m != s_now) { if (tess.vertexCount) vita_hud_flush(); s_now = m; } }
void RB_StretchPicCmd(GfxRenderCommandExecState *); void RB_StretchPicCmdFlipST(GfxRenderCommandExecState *); void RB_StretchPicRotateXYCmd(GfxRenderCommandExecState *); void RB_StretchPicRotateSTCmd(GfxRenderCommandExecState *); void RB_DrawQuadPicCmd(GfxRenderCommandExecState *); void RB_DrawText2DCmd(GfxRenderCommandExecState *); void RB_DrawFramedCmd(GfxRenderCommandExecState *);
// A frame around a page: sixteen points, up to nine pieces (RB_DrawFramedCmd); the list of quads wants the four points of each.
static void framed(const GfxCmdDrawFramed2D *c)
{
    vita_hud_flush(); GfxRenderCommandExecState e; e.cmd = c; RB_DrawFramedCmd(&e); if (tess.vertexCount != 16) return; static GfxVertex p[16]; memcpy(p, tess.verts, sizeof p); const int n = tess.indexCount / 6; for (int i = 0; i < n; ++i) { const auto *x = tess.indices + 6 * i; tess.verts[4 * i] = p[x[0]]; tess.verts[4 * i + 1] = p[x[1]]; tess.verts[4 * i + 2] = p[x[2]]; tess.verts[4 * i + 3] = p[x[5]]; }
    tess.vertexCount = 4 * n; vita_hud_flush();
}
static void run(void)
{
    GfxRenderCommandExecState e; s_now = nullptr; s_win = 0; tess.vertexCount = tess.indexCount = 0; static GfxPrimStats stats; gfxCmdBufState.prim.primStats = &stats; s_cutOn = false; gfxCmdBufSourceState.sceneDef.time = vita_menu_ms(); /* what the letters' effects run on */
    for (int at = 0; at < s_cmd.used;)
    {
        const GfxCmdHeader *h = (const GfxCmdHeader *)(s_cmd.b + at); if (!h->byteCount) break; at += h->byteCount; e.cmd = h; if (const int w = h->ui3d ? (h->ui3d & 127) + 1 : 0; w != s_win) { vita_hud_flush(); s_win = w; }
        switch (h->id) { case RC_STRETCH_PIC: RB_StretchPicCmd(&e); break; case RC_STRETCH_PIC_FLIP_ST: RB_StretchPicCmdFlipST(&e); break; case RC_STRETCH_PIC_ROTATE_XY: RB_StretchPicRotateXYCmd(&e); break; case RC_STRETCH_PIC_ROTATE_ST: RB_StretchPicRotateSTCmd(&e); break; case RC_DRAW_QUAD_PIC: RB_DrawQuadPicCmd(&e); break; case RC_DRAW_TEXT_2D: s_text = ((const GfxCmdDrawText2D *)h)->text; RB_DrawText2DCmd(&e); break; case RC_DRAW_FRAMED: framed((const GfxCmdDrawFramed2D *)h); break;
        case RC_SET_CUSTOM_CONSTANT: vita_hud_flush(); memcpy(s_const, ((const GfxCmdSetCustomConstant *)h)->vec, sizeof s_const); break;
        case RC_SET_SCISSOR: { vita_hud_flush(); const GfxCmdSetScissor *c = (const GfxCmdSetScissor *)h; s_cutOn = c->enabled; s_cut[0] = c->scissor.x; s_cut[1] = c->scissor.y; s_cut[2] = c->scissor.x + c->scissor.width; s_cut[3] = c->scissor.y + c->scissor.height; break; }
        default: { static unsigned said; if (!(said & 1u << h->id)) said |= 1u << h->id, printf("VITA display: command %d left out\n", h->id); } }
    }
    vita_hud_flush();
}
// ---- the client's state ----
const char *vita_hud_words(unsigned int index) { return sv.configstrings[index] ? SL_ConvertToString(sv.configstrings[index], SCRIPTINSTANCE_SERVER) : ""; }
bool vita_client_memory(void) // the client's own records; in another Vita's game they are there before the display is (join.cpp)
{
    if (!cgsArray) cgsArray = (cgs_t *)calloc(1, sizeof(cgs_t)); if (!clients) clients = (clientActive_t *)calloc(1, sizeof(clientActive_t)); if (!clientConnections) clientConnections = (clientConnection_t *)calloc(1, sizeof(clientConnection_t)); return cgsArray && clients && clientConnections;
}
bool g_front; static bool begin(void)
{
    vita_ui3d_begin();
    vidConfig_t &v = cls.vidConfig; v.displayWidth = v.sceneWidth = 960; v.displayHeight = v.sceneHeight = 544; v.aspectRatioWindow = 16 / 9.0f; v.aspectRatioScenePixel = v.aspectRatioDisplayPixel = 1;
    ScrPlace_SetupViewport(&scrPlaceView[0], 0, 0, 960, 544); ScrPlace_SetupViewport(&scrPlaceFull, 0, 0, 960, 544); ScrPlace_SetupUnsafeViewport(&scrPlaceFullUnsafe, 0, 0, 960, 544);
    if (!vita_client_memory()) { printf("VITA display: no memory\n"); return false; }
    printf("VITA display: client's settings\n"); CG_RegisterDvars(); CG_AntiBurnInHUD_RegisterDvars(); _Dvar_RegisterBool("gpad_enabled", 1, 1, "Game pad enabled"); Dvar_SetBoolByName("gpad_enabled", 1); if (!rgp.defaultMaterial) rgp.defaultMaterial = Material_RegisterHandle("$default", 7); void vita_cg_pictures(void); vita_cg_pictures(); // the PC's stand-in for a missing picture
    cl_hudDrawsBehindUI = _Dvar_RegisterBool("cl_hudDrawsBehindUI", 1, 0, "");
    Expression_Init(); printf("VITA display: menus\n"); UI_RegisterDvars(); String_Init(); UI_AssetCache(); if (!cls.spinnerMaterial) cls.spinnerMaterial = Material_RegisterHandle("spinner_wedge", 3); if (vita_mp()) { void __cdecl UI_GetGameTypesList(); void UI_LoadMaps(); UI_GetGameTypesList(); UI_LoadMaps(); } /* the names of modes and maps: UI_Init */ if (g_front) { ScrPlace_SetupUI3DForFullscreen(R_UI3D_ScrPlaceFromTextureWindow(0), &scrPlaceFull); return true; } // the pages under an open one are drawn into window 0, as large as the screen
#include "hudmedia.inc"
    if (!cg_weaponsArray[0]) cg_weaponsArray[0] = (weaponInfo_s *)calloc(2048, sizeof(weaponInfo_s)); if (!cg_weaponsArray[0]) return false; for (unsigned i = 1; i < BG_GetNumWeapons(); ++i) CG_RegisterWeapon(0, i);
     memset(&cgDC[0], 0, sizeof cgDC[0]); Menu_Setup(&cgDC[0]); if (vita_mp()) CG_LoadHudMenu(0); else CG_LoadHudMenu_SP(0); printf("VITA display: %d menus\n", cgDC[0].menuCount); if (Dvar_GetInt("vita_items") > 1) for (int i = 0; i < cgDC[0].menuCount; ++i) if (const menuDef_t *m = cgDC[0].Menus[i]) { printf("VITA menu %d %s\n", i, m->window.name); Cmd_ExecuteSingleCommand(0, 0, va("bo1_dumpmenu %s", m->window.name)); } CG_SP_SetupScoreboardDvars();
    { static const char *const T[][2] = { { "PLATFORM_DEMO_FOLLOWNEXTPLAYER", "^3R^7 Follow next player" }, { "PLATFORM_DEMO_FOLLOWPREVIOUSPLAYER", "^3L^7 Follow previous player" }, { "PLATFORM_THIRDPERSON_SPEC_PC", "Press ^3X^7 for 3rd person view" }, { "PLATFORM_FIRSTPERSON_SPEC_PC", "Press ^3X^7 for 1st person view" }, { "PLATFORM_FREELOOK_SPEC_PC", "Press ^3X^7 for Free Cam" }, { "PLATFORM_PRESS_TO_BACK_OUT", "Press^3 CIRCLE ^7to Back Out" }, { "PLATFORM_SQUAD_BACK", "Press^3 CIRCLE ^7to Back Out" }, { "PLATFORM_EOG_PRESS_ESC", "Press^3 START^7 to^3 Create a Class^7 and more." }, { "PLATFORM_ESC", "CIRCLE" }, { "PLATFORM_ZOOMIN", "^3R^7 Zoom In" }, { "PLATFORM_ZOOMOUT", "^3L^7 Zoom Out" }, { "PLATFORM_PAN", "^3STICK^7 Pan" }, { "PLATFORM_SKIP", "^3X^7 skip" }, { "PLATFORM_CONTINUE", "Press X to Continue" }, { "PLATFORM_PRESS_START_BUTTON", "Press START" }, { "PLATFORM_PRESS_ESCAPE_TO_EXIT", "Press CIRCLE to Exit" }, { "PLATFORM_CHECK_PRO_STATUS", "^3SQUARE^7" }, { "PLATFORM_UPGRADE_TO_PRO", "^3SQUARE^7" }, { "PLATFORM_PERKS_BUTTON_TOGGLE_PRO", "Toggle Pro Perks ^3SQUARE^7" }, { "PLATFORM_RC_BOMB_STEERING", "^3LEFT STICK^7 Steering" }, { "PLATFORM_HOLD_BREATH", "Hold^3 &&1 ^7to steady" } }; for (auto &t : T) if (LocalizeEntry *e = DB_FindXAssetHeader(ASSET_TYPE_LOCALIZE_ENTRY, (char *)t[0], 0, 0).localize) e->value = t[1]; } // the PC's names its mouse
    if (Dvar_GetInt("bo1_exprdebug")) for (unsigned i = 1; i < BG_GetNumWeapons(); ++i) { const WeaponVariantDef *v = BG_GetWeaponVariantDef(i); const WeaponDef *d = BG_GetWeaponDef(i); if (!v->szInternalName || (strncmp(v->szInternalName, "m14", 3) && strncmp(v->szInternalName, "ak74u", 5))) continue; printf("VITA gun %s hides:", v->szInternalName); for (int t = 0; t < 32 && v->hideTags && v->hideTags[t]; ++t) printf(" %s", SL_ConvertToString(v->hideTags[t], SCRIPTINSTANCE_SERVER)); if (const XModel *m = d->gunXModel ? d->gunXModel[0] : nullptr) { printf("; %s has:", m->name); for (int n = 0; n < m->numBones; ++n) printf(" %s", SL_ConvertToString(m->boneNames[n], SCRIPTINSTANCE_SERVER)); } printf("\n"); }
    return true;
}
// The columns of a game alone (points, kills, headshots): this engine always runs as a server for the network, which would give those of a game with others.
static void scoreboard(void) { int n = 0; for (int i = 0; i < level.maxclients; ++i) n += g_entities[i].r.inuse && g_entities[i].client; const bool alone = n < 2 && Dvar_GetBool("systemlink"); if (alone) Dvar_SetBoolByName("systemlink", 0); CG_SP_DrawScoreboard(0); if (alone) Dvar_SetBoolByName("systemlink", 1); } // by name: it is a word, not a yes or no
// Everybody in the game, best first, as the snapshot gives them to a client (CG_SetNextSnap, CG_ParseScores).
static void players(cg_s *C)
{
    int n = 0, who[32]; memset(C->teamPlayers, 0, sizeof C->teamPlayers); for (int k = 0; k < level.maxclients && k < 32; ++k)
    {
        clientInfo_t &i = C->bgs.clientinfo[k]; const gclient_s *g = g_entities[k].client; const bool there = g && (k == g_me || g->sess.connected == CON_CONNECTED); i.infoValid = i.nextValid = there; if (!there) continue; i.attachedVehEntNum = g->sess.cs.attachedVehEntNum; i.attachedVehSeat = g->sess.cs.attachedVehSeat;
        const clientState_s &c = g->sess.cs; i.clientNum = k; i.score = c.score; i.team = c.team; i.ffaTeam = c.ffaTeam; i.rank = c.rank; i.prestige = c.prestige; i.needsRevive = c.needsRevive; i.lastStandStartTime = c.lastStandStartTime; i.xuid = c.xuid; snprintf(i.name, sizeof i.name, "%s", c.name); if ((unsigned)c.team < 4) ++C->teamPlayers[c.team];
        int at = n++; for (; at && C->bgs.clientinfo[who[at - 1]].score.score < c.score.score; --at) who[at] = who[at - 1]; who[at] = k;
    }
    C->nextSnap->numClients = n; C->numScores = n; for (int k = 0; k < 32; ++k) C->scoreOrder[k] = k < n ? who[k] : 32;
    if (!vita_mp() || !(g_hudScores || C->nextSnap->ps.pm_type == 5)) return; // the rows' columns and small pictures (CG_UnpackMatchState, CG_CopyScoreFromClientState), while they show
    for (int k = 0; k < 4; ++k) C->scoreboardColumnTypes[k] = level.matchState.unarchivedState.scoreboardColumnTypes[k]; for (int k = 0; k < n; ++k) { clientInfo_t &i = C->bgs.clientinfo[who[k]]; i.score.ping *= cg_ScoresPing_Interval->current.integer; const int icon = i.score.status_icon; i.hStatusIcon = icon > 0 && icon <= 8 ? Material_RegisterHandle(CL_GetConfigString(icon + 3091), 7) : nullptr; CL_GetRankIcon(i.rank, i.prestige, &i.hRankIcon); } CG_UpdateMatchScoreboard(0);
}
// CG_Draw2DInternal's order for the multiplayer game.
extern const dvar_s *ui_showEndOfGame; void __cdecl CG_ScanForCrosshairEntity(int localClientNum);
void vita_mp_words(void); static void multiplayer(cg_s *C, const playerState_s &ps)
{
    vita_mp_words(); CG_DrawGenericOverlay(0, 0); const bool hud = CG_ShouldDrawHud(0); if (ps.pm_type == 5) { DrawIntermission(0); C->showScores = 1; C->scoreFadeTime = C->time; if (!CG_IsScoreboardDisplayed(0)) CG_DrawScoreboard(0); return; } if (ui_showEndOfGame->current.enabled) Dvar_SetBool((dvar_s *)ui_showEndOfGame, 0);
    CG_CompassIncreaseRadarTime(0); CG_CompassUpdateActors(0); const bool scores = CG_IsScoreboardDisplayed(0);
    if (ps.pm_type == 4) { if (hud) { CG_UpdatePlayerNames(0); CG_Draw2dHudElems(0, 0); Menu_PaintAll(0, &cgDC[0]); CG_Draw2dHudElems(0, 1); } }
    else { CG_ScanForCrosshairEntity(0); CG_DrawCrosshair(0); if (hud) { if (ps.pm_type < 9) CG_UpdatePlayerNames(0); CG_Draw2dHudElems(0, 0); Menu_PaintAll(0, &cgDC[0]); } CG_Draw2dHudElems(0, 1); }
    CG_DrawGenericOverlay(1, 0); const bool shown = CG_DrawScoreboard(0); (void)scores; if (!hud) return;
    if (!(ps.eFlags & 0x4000) || ps.vehicleType != 6) { if (!CG_KillCamEntityEnabled(0)) { CG_DrawFlashDamage(C); CG_DrawDamageDirectionIndicators(0); } CG_DrawGrenadeIndicators(0); CG_ScreenBurn(0); CG_ScreenElectrified(0); }
    if (!shown && (C->matchUIVisibilityFlags & 0x800)) CG_DrawSpectatorMessage(0);
}
// Choosing a place on the map for a strike (CG_HandleLocationSelectionInput, and its beginning in CG_DrawActiveFrame): both sticks move the cursor, for the strikes with a direction the right one turns the arrow; X or R confirms, circle gives up.
extern const dvar_t *cg_mapLocationSelectionCursorSpeed;
bool vita_locate(const playerState_s &ps, usercmd_s *cmd, float lx, float ly, float rx, float ry, unsigned hit)
{
    static bool on; if (!cgArray || s_state != 1) return false; cg_s *C = cgArray; const bool now = ps.locationSelectionInfo && !(ps.otherFlags & 0x1A); if (!now || !on) { C->selectedLocation[0] = C->selectedLocation[1] = 0.5f; for (auto &l : C->selectedLocations) l[0] = l[1] = -1; C->lastTimeSelected = 0; } if (now != on) printf("VITA place on the map: %s, kind %d, at %d s\n", now ? "choosing" : "done", ps.locationSelectionType, level.time / 1000); on = now; if (!now) return false;
    cmd->button_bits.setBit(29); const float speed = cg_mapLocationSelectionCursorSpeed->current.value * 0.05f, aspect = C->compassMapWorldSize[1] ? C->compassMapWorldSize[0] / C->compassMapWorldSize[1] : 1; const bool turns = ps.locationSelectionType == LOC_SEL_NAPALM || ps.locationSelectionType == LOC_SEL_AIRSTRIKE; const float m = lx * lx + ly * ly; if (m > 1) lx /= sqrtf(m), ly /= sqrtf(m);
    C->selectedLocation[0] += lx * speed; C->selectedLocation[1] += ly * aspect * speed; if (turns) { if (fabsf(rx) > 0.5f || fabsf(ry) > 0.5f || fabsf(rx * ry) > 0.125f) C->selectedYaw[0] = -ry, C->selectedYaw[1] = rx; } else C->selectedLocation[0] += rx * speed, C->selectedLocation[1] += ry * aspect * speed, C->selectedYaw[0] = C->selectedYaw[1] = 0;
    for (float &v : C->selectedLocation) v = fmaxf(0, fminf(1, v)); if (hit & 0x2000) cmd->button_bits.setBit(17);
    if (hit & 0x4200 && C->lastTimeSelected + 200 < level.time) { for (int k = 0; k < 2; ++k) cmd->selectedLocation[k] = (char)((int)(C->selectedLocation[k] * 255) + 128); for (auto &l : C->selectedLocations) if (l[0] == -1) { l[0] = C->selectedLocation[0]; l[1] = C->selectedLocation[1]; break; } C->lastTimeSelected = level.time; const float d[3] = { C->selectedYaw[0], C->selectedYaw[1], 0 }; float a[3]; vectoangles(d, a); cmd->selectedYaw = (int)(360 - a[1]) / 2; cmd->button_bits.setBit(16); printf("VITA place on the map: %.2f %.2f, turned %d, at %d s\n", C->selectedLocation[0], C->selectedLocation[1], cmd->selectedYaw * 2 & 510, level.time / 1000); }
    return true;
}
// The multiplayer game's main menu: no level, no player, only the menus.
bool vita_front_begin(void) { if (!cgArray) { cgArray = (cg_s *)memalign(128, sizeof(cg_s)); if (!cgArray) return false; memset((void *)cgArray, 0, sizeof(cg_s)); cgArray->snap = cgArray->nextSnap = (snapshot_s *)cgArray->activeSnapshotsMP[0]; } if (!s_state) s_state = begin() ? 1 : 2; return s_state == 1; }
void vita_front_draw(HudList &h) { const uint64_t t0 = vita_now_us(); h.quads = h.runs = 0; if (s_state != 1 || !gfxFlats()) return; cgArray->time = vita_menu_ms(); cgDC[0].realTime = vita_menu_ms(); s_cmd.used = 0; s_cmd.open = true; H = &h; if (vita_loading_on()) vita_loading_paint(); else vita_menu_step(); s_cmd.open = false; run(); H = nullptr; for (int w = 0; w < 2; ++w) { const ScreenPlacement &p = *R_UI3D_ScrPlaceFromTextureWindow(w); h.win[w][0] = (short)p.realViewportSize[0]; h.win[w][1] = (short)p.realViewportSize[1]; } const float ms = (vita_now_us() - t0) / 1000.0f; g_hudMs[0] += (ms - g_hudMs[0]) * 0.05f; if (ms > g_hudMs[1]) g_hudMs[1] = ms; vita_loading_drawn(h); }
bool vita_client_begin(void) { if (!cgArray) return false; if (!s_state) s_state = begin() ? 1 : 2; return s_state == 1; } // for the sound (cgame.cpp), also with the display off
void vita_hud_step(HudList &h, float fov, const float *eye, const float *angles)
{
    h.quads = h.runs = 0; if (!(g_hudOn || g_menuLevel || g_menuOver || g_pauseAsk) || s_state == 2 || !cgArray || !gfxFlats()) return; const uint64_t t0 = vita_now_us(); if (!s_state) { s_state = begin() ? 1 : 2; if (s_state == 2) return; }
    cg_s *C = cgArray; const gentity_s *me = &g_entities[g_me]; const playerState_s &ps = me->client->ps; memcpy((void *)&C->predictedPlayerState, &ps, sizeof ps); memcpy((void *)&C->nextSnap->ps, &ps, sizeof ps); for (hudelem_s *e : { C->nextSnap->ps.hud.current, C->nextSnap->ps.hud.archival }) for (int k = 0; k < 31 && e[k].type; ++k) e[k].fontScale = ((int)floorf((e[k].fontScale - 1) * 10 + 0.5f) & 63) * 0.1f + 1; // what is left of it on the original's way through the net (sv_msg_write.cpp: 6 bits, so 8 becomes 1.6)
    C->nextSnap->serverTime = C->time = level.time; C->clientNum = g_me; C->drawHud = 1; if (vita_mp()) { static int icons; for (; icons < bg_numVehicleInfos; ++icons) CG_RegisterVehicleMaterial(icons); } /* helicopters on the small map */ extern int g_vitaClockLost; cgDC[0].realTime = level.time + g_vitaClockLost;
    clientInfo_t &i = C->bgs.clientinfo[g_me]; C->physicsTime = level.time; players(C); if (C->showScores && !g_hudScores) C->scoreFadeTime = level.time; C->showScores = g_hudScores; // CG_ScoresDown_f, CG_ScoresUp_f
    i.clientUIVisibilityFlags = me->client->sess.cs.clientUIVisibilityFlags; C->matchUIVisibilityFlags = level.matchState.archivedState.matchUIVisibilityFlags | level.matchState.unarchivedState.matchUIVisibilityFlags; C->weaponSelect = ps.weapon; CL_LocalClient_SetCUIFlag(0, 32); CL_UpdateUIVisibilityBits(0);
    static int dump = Dvar_GetInt("bo1_exprdebug"), at; if (dump && at == dump - 1) printf("VITA hud: should %d, enable %d, cg_drawHUD %d hud_drawHUD %d drawHud %d fade %g weapFlags %x\n", CG_ShouldDrawHud(0), hud_enable->current.enabled, cg_drawHUD->current.enabled, hud_drawHUD->current.enabled, C->drawHud, hud_fade_ammodisplay->current.value, ps.weapFlags); if (dump && ++at == dump) for (int k = 0; k < cgDC[0].menuCount; ++k) { menuDef_t *m = cgDC[0].Menus[k]; itemDef_s d = {}; d.parent = m; printf("VITA menu %s: visible %d (window %d, bits %llx show %llx hide %llx) flags %x %x, %d items, rect %g %g %g %g\n", m->window.name, Menu_IsVisible(0, &cgDC[0], m), Window_IsVisible(0, &m->window), (unsigned long long)sharedUiInfo.visibilityBits[0], (unsigned long long)m->showBits, (unsigned long long)m->hideBits, m->window.staticFlags, Window_GetDynamicFlags(0, &m->window), m->itemCount, m->window.rect.x, m->window.rect.y, m->window.rect.w, m->window.rect.h); UI_DumpExpression("visible", &m->visibleExp); for (int q = 0; q < m->itemCount && Menu_IsVisible(0, &cgDC[0], m); ++q) { itemDef_s *t = m->items[q]; printf("VITA    item %s type %d visible %d flags %x color %g show %llx hide %llx owner %d\n", t->window.name ? t->window.name : "-", t->type, Item_IsVisible(0, 0, t), t->window.staticFlags, t->window.foreColor[3], (unsigned long long)t->showBits, (unsigned long long)t->hideBits, t->window.ownerDraw); UI_DumpExpression("visible", &t->visibleExp); } }
    // what the crosshair and the fading of the ammo go by: the field of view (CG_CalcFov) and the player's last two commands
    const float t = tanf(fov * (float)M_PI / 360) * 0.75f; C->refdef.tanHalfFovX = t * 960 / 544; C->refdef.tanHalfFovY = t; C->refdef.fov_x = fov; if (eye) { memcpy(C->refdef.vieworg, eye, 12); AnglesToAxis(angles, C->refdef.viewaxis); C->frametime = 50; extern int g_vitaScoreBar[32]; if (!vita_joined()) for (int k = 0; k < 4; ++k) if (gclient_s *c = g_entities[k].client; c && c->sess.connected == CON_CONNECTED) { const gclientSpExt &x = G_ClientSpExt(c); int *v = g_vitaArcade[k]; v[0] = x.revives; v[1] = c->sess.cs.score.assists; v[2] = x.downs; /* v[3]: g_client_fields.cpp */ v[4] = g_vitaScoreBar[k]; } } if (!vita_joined()) { clientActive_t &A = clients[0]; ++A.cmdNumber; A.cmds[A.cmdNumber & 127] = svs.clients[0].lastUsercmd; } CG_CheckTimedMenus(0);
    { float a[3]; vectoangles(C->refdef.viewaxis[0], a); C->gunPitch = a[0], C->gunYaw = a[1]; } // CG_CalculateWeaponMovement_SaveAngles: a scope's picture sits where the eye looks
    s_cmd.used = 0; s_cmd.open = true; H = &h; 
    // CG_Draw2DInternal's order; left out: what needs other players, a demo or the net, and the grenade marks (no client entities yet)
    if (ps.pm_type == 5) C->scoreFadeTime = C->physicsTime; // CG_SP_DrawIntermission: the scoreboard stays, the scripts' "GAME OVER" is drawn over it
    if (vita_mp()) { if (g_hudOn) { auto &state = clientUIActives[0].connectionState; const auto was = state; state = CA_ACTIVE; /* else the menus' timeleft() says 0 at the host, who is no client of anybody */ multiplayer(C, ps); state = was; } } else if (g_hudOn || g_menuLevel) { if (!(ps.eFlags2 & 0x40000)) CG_DrawFlashDamage(C); if (ps.pm_type == 5) scoreboard(); CG_DrawDamageDirectionIndicators(0); if (C->nextSnap->numEntities && !com_spCampaign) CG_ScanForCrosshairEntity(0); CG_DrawCrosshair(0); if (C->nextSnap->numEntities && !com_spCampaign && ps.pm_type < 9) CG_UpdatePlayerNames(0); /* the others in co-op */ CG_Draw2dHudElems(0, 0); Menu_PaintAll(0, &cgDC[0]); CG_Draw2dHudElems(0, 1); if (ps.pm_type != 5) scoreboard(); CG_SP_DrawScreenFade(0); } vita_menu_step();
    s_cmd.open = false; run(); H = nullptr; for (int w = 0; w < 2; ++w) { const ScreenPlacement &p = *R_UI3D_ScrPlaceFromTextureWindow(w); h.win[w][0] = (short)p.realViewportSize[0]; h.win[w][1] = (short)p.realViewportSize[1]; } if (dump && at == dump) for (int k = 0; k < h.runs; ++k) { const HudVert *v = h.v + 4 * h.run[k].first; printf("VITA drawn in %d: %s, %d quads, from %.0f %.0f to %.0f %.0f, colour %08x\n", h.run[k].win, gfxFlatName(h.run[k].mat), h.run[k].count, v[0].x, v[0].y, v[h.run[k].count * 4 - 2].x, v[h.run[k].count * 4 - 2].y, v[0].c); }
    const float ms = (vita_now_us() - t0) / 1000.0f; g_hudMs[0] += (ms - g_hudMs[0]) * 0.05f; if (ms > g_hudMs[1]) g_hudMs[1] = ms;
}
// The menu "pregame" (ui/pregame.menu), which the game shows for three seconds when a level is ready and its film still runs.
bool vita_hud_skip(HudList &h)
{
    h.quads = h.runs = 0; if (!gfxFlats() || !vita_client_begin()) return false; Sys_EnterCriticalSection(CRITSECT_DBHASH); const bool there = DB_FindXAssetEntry(ASSET_TYPE_MENU, "pregame") != nullptr; Sys_LeaveCriticalSection(CRITSECT_DBHASH); if (!there) { printf("VITA display: no menu pregame\n"); return false; }
    menuDef_t *m = DB_FindXAssetHeader(ASSET_TYPE_MENU, (char *)"pregame", 1, -1).menu; s_cmd.used = 0; s_cmd.open = true; H = &h; Window_SetDynamicFlags(0, &m->window, 16388); Menu_Paint(0, &cgDC[0], 0, m, (const ScreenPlacement *)-1); s_cmd.open = false; run(); H = nullptr; return h.quads > 0;
}
// The button that does it on the Vita, for the hints ("Press & hold ... to buy"): as in vita_pad_command.
const char *vita_gas_command(); // test.cpp
const char *vita_button(const char *c)
{
    if (com_spCampaign && !strcasecmp(c, "+gas")) if (const char *k = vita_gas_command()) c = k;
    static const char *const T[][2] = { { "+activate", "SQUARE" }, { "+usereload", "SQUARE" }, { "+reload", "SQUARE" }, { "+attack", "R" }, { "+speed_throw", "L" }, { "+ads", "L" }, { "+toggleads_throw", "L" }, { "+gostand", "X" }, { "+stance", "CIRCLE" }, { "togglecrouch", "CIRCLE" }, { "+frag", "UP" }, { "+smoke", "TOUCH UP LEFT" }, { "+melee", "TOUCH RIGHT" }, { "+actionslot 1", "TOUCH DOWN LEFT" }, { "+toggleprone", "CIRCLE" }, { "+prone", "CIRCLE" }, { "+vehicleboost", "X" }, { "+forward", "LEFT STICK" }, { "+back", "LEFT STICK" }, { "+movestick", "LEFT STICK" }, { "+lookstick", "RIGHT STICK" }, { "+gas", "LEFT STICK" }, { "+actionslot 3", "LEFT" }, { "+actionslot 4", "RIGHT" }, { "+sprint", "DOWN" }, { "+breath_sprint", "DOWN" }, { "weapnext", "TRIANGLE" }, { "+weapnext_inventory", "TRIANGLE" } };
    if (g_padButtons) { const int l = g_padButtons; const bool aim = !strcasecmp(c, "+speed_throw") || !strcasecmp(c, "+ads") || !strcasecmp(c, "+toggleads_throw"); if (l == 1 || l == 3) { if (!strcasecmp(c, "+melee")) return "CIRCLE"; if (!strcasecmp(c, "+stance") || !strcasecmp(c, "togglecrouch")) return "TOUCH RIGHT"; } if (l == 2) { if (!strcasecmp(c, "+attack")) return "L"; if (aim) return "R"; } if (l == 4) { if (!strcasecmp(c, "+frag")) return "L"; if (aim) return "UP"; } }
    for (auto &t : T) if (!strcasecmp(c, t[0])) return t[1]; return nullptr;
}
// The user name in the Vita's settings (or name.txt), the same for the lobby and the game.
const char *vita_link_name(void); const char *vita_name(void) { return vita_link_name(); }
