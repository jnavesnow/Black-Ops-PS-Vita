// The game's own menus (ui/menus.txt, ui/ingame.txt: main.menu, levels.menu, options ...), worked by the original's menu code (ui_shared.cpp, ui_main.cpp).
// The main menu is a level: its scripts open the menus with server commands; the menus are drawn on the screens in the room (windows of the "ui3d" picture) and answer the scripts with "cmd mlvl".
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_cmds_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server/sv_game.h>
#include <cgame/cg_local.h>
#include <client/cl_keys.h>
#include <client/screen_placement.h>
#include <client_mp/cl_main_mp.h>
#include <client_mp/sv_client_mp.h>
#include <database/db_registry.h>
#include <gfx_d3d/r_ui3d.h>
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <ui/ui_feeders.h>
#include "ime.h"
#include <ui/ui_atoms.h>
#include <ui/keycodes.h>
#include <ui/ui_main.h>
#include <ui/ui_shared.h>
#include <ui/ui_shared_obj.h>
#include <ui/ui_utils.h>
#include <ui_mp/ui_main_mp.h>
#include <universal/dvar.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <atomic>
#include "menu.h"
#include "join.h"
#include "lobby.h"
#include "platform.h"
void Dec20_Init(); void Dec20_Attach(int); void Dec20_Exit(int); void Dec20_Update(); void Dec20_KeyEvent(int, int key, int down, unsigned time); /* the terminal in the room (engine/src/dec20) */ enum { TERMINAL = 0x100 };
extern Ui3dStatus g_ui3dStatus; void vita_restart_with(const char *map, const char *args); bool __cdecl Com_IsSPFrontEndRunning(); void CG_SP_OpenMainMenuCommand(int); void CG_SP_CloseMainMenuCommand(int); void vita_restart_map(const char *map); void vita_restart_alone(void); void vita_quit(void); unsigned int __cdecl Sys_Milliseconds();
bool vita_others(void); /* does anyone else play */ char g_filmName[64]; bool g_filmCircle; volatile unsigned g_filmTurn; bool g_menuOpen, g_menuLevel, g_menuOver; volatile bool g_settingsOpen, g_settingsReset, g_pauseAsk, g_settingsShown; static bool s_ready; static int s_state; enum { LEVEL = 3 }; int vita_menu_ms(void) { return g_front ? (int)(vita_now_us() / 1000) : level.time; } const char *vita_online_refuses(const char *menu, const char *item); bool vita_online_text(const char *t); bool vita_online_opens(const char *menu); unsigned vita_online_step(UiContext &d, unsigned hit); /* online.cpp */
// The engine rests while a menu stands over a level, as the original does alone; with others in the game it goes on.
bool vita_mp(void); bool vita_paused(void) { return !g_menuLevel && !vita_mp() && (g_menuOver || g_settingsShown) && level.time > 1000 && !vita_others(); }
bool vita_others(void) { if (vita_joined()) return true; for (int i = 1; i < level.maxclients; ++i) if (svs.clients[i].header.state >= CS_CONNECTED) return true; return false; }
// ---- words from the server's scripts to the player's side, and back ----
struct Words { char t[24][256]; std::atomic<unsigned> in, out; bool put(const char *s) { const unsigned i = in; if (i - out >= 24) return false; snprintf(t[i % 24], 256, "%s", s); in = i + 1; return true; } const char *get() { static char o[256]; if (out == in) return nullptr; memcpy(o, t[out % 24], 256); ++out; return o; } }; static Words s_down, s_up;
char *__cdecl CL_GetConfigString(unsigned int); int __cdecl Load_ScriptMenu(int localClientNum, const char *pszMenu, int imageTrack); bool vita_mp(void); void vita_mp_word(const char *c); void vita_client_word(const char *c); /* cgame.cpp */ void vita_server_command(int client, const char *c) { if ((client != g_me && client >= 0) || !*c || (c[1] && c[1] != ' ' && c[1] != '\n')) return; vita_client_word(c); if (vita_mp() && *c == 'B') { void LiveStats_OfflineStable(void); LiveStats_OfflineStable(); } if (vita_mp()) return vita_mp_word(c); if (strchr("bZ<.;IDE", *c) && !s_down.put(c)) printf("VITA menu: a command lost: %s\n", c); }
// ---- the Sound page's volumes: the program starts anew with every map, so they are kept on the card ----
float g_volume[5] = { 1, 1, 1, 1, 1 }; static const char *const VOLUME[5] = { "snd_menu_voice", "snd_menu_music", "snd_menu_sfx", "snd_menu_cinematic", "snd_menu_master" }, *const VOLUMES = "ux0:data/blackops/volume.txt";
void vita_volumes_read(void) { if (FILE *f = fopen(VOLUMES, "r")) { for (float &v : g_volume) { float x; if (fscanf(f, "%f", &x) == 1 && x >= 0 && x <= 1) v = x; } fclose(f); } }
void vita_volumes_step(void) // on the sound engine's thread
{
    static bool set; if (!set) { set = true; for (int i = 0; i < 5; ++i) Dvar_SetFloatByName(VOLUME[i], g_volume[i]); return; } static uint64_t changed; const uint64_t t = vita_now_us(); for (int i = 0; i < 5; ++i) if (const float v = Dvar_GetFloat(VOLUME[i]); v != g_volume[i]) g_volume[i] = v, changed = t;
    if (changed && t - changed > 500000) { changed = 0; if (FILE *f = fopen(VOLUMES, "w")) { for (float v : g_volume) fprintf(f, "%.2f ", v); fclose(f); } printf("VITA volumes: voice %.2f, music %.2f, sfx %.2f, cinematics %.2f, all %.2f\n", g_volume[0], g_volume[1], g_volume[2], g_volume[3], g_volume[4]); }
}
// ---- the Gamepad page: its settings are the port's own (kept with the others, show.cpp) ----
static const char *const STICKS[4] = { "thumbstick_default", "thumbstick_southpaw", "thumbstick_legacy", "thumbstick_legacysouthpaw" }, *const BUTTONS[5] = { "buttons_default", "buttons_experimental", "buttons_lefty", "buttons_nomad", "buttons_charlie" };
static void controls(void) // each step in the main menu: what the page changed goes to the pad, what the list of settings changed goes to the page
{
    static bool begun; static int was[4] = { -1, -1, -1, -1 }; int *const own[4] = { &g_padInvert, &g_padSense, &g_padSticks, &g_padButtons };
    if (!begun) { begun = true; _Dvar_RegisterBool("input_invertPitch", 0, 1, "Invert gamepad pitch"); _Dvar_RegisterFloat("input_viewSensitivity", 1, 0.0001f, 5, 1, "View Sensitivity"); _Dvar_RegisterString("gpad_sticksConfig", "thumbstick_default", 1, ""); _Dvar_RegisterString("gpad_buttonsConfig", "buttons_default", 1, ""); _Dvar_RegisterBool("gpad_present", 1, 0x40, "Game pad present"); }
    Dvar_SetBoolByName("ui_ethernetLinkActive", 1); Dvar_SetBoolByName("gpad_enabled", 1); Dvar_SetBoolByName("gpad_present", 1); auto pick = [](const char *v, const char *const *list, int n) { const char *s = Dvar_GetString(v); for (int i = 0; i < n; ++i) { const size_t l = strlen(list[i]); if (!strncasecmp(s, list[i], l) && (!s[l] || s[l] == '_' || s[l] == '.')) return i; } return 0; };
    int page[4] = { Dvar_GetBool("input_invertPitch"), 1, pick("gpad_sticksConfig", STICKS, 4), pick("gpad_buttonsConfig", BUTTONS, 5) }; { const float v = Dvar_GetFloat("input_viewSensitivity"); for (int i = 0; i < SENSES; ++i) if (fabsf(v - SENSE[i]) < fabsf(v - SENSE[page[1]])) page[1] = i; }
    bool all = false; for (int i = 0; i < 4; ++i) if (was[i] != *own[i]) all = true, was[i] = *own[i]; else if (page[i] != was[i]) { was[i] = *own[i] = page[i]; g_padSave = true; printf("VITA controls: inversion %d, sensitivity %d, sticks %s, buttons %s\n", g_padInvert, g_padSense, STICKS[g_padSticks], BUTTONS[g_padButtons]); }
    if (all) { Dvar_SetBoolByName("input_invertPitch", g_padInvert); Dvar_SetFloatByName("input_viewSensitivity", SENSE[g_padSense]); Dvar_SetStringByName("gpad_sticksConfig", (char *)STICKS[g_padSticks]); Dvar_SetStringByName("gpad_buttonsConfig", (char *)BUTTONS[g_padButtons]); }
}
// The tabs SETTINGS and CONTROLS answer to the PC's mouse alone; here R, or right from the list of the Settings, goes to the controls, and L, or left from their list, back.
static bool controlsPage(const char *n) { for (const char *p : { "options_controls_new_pc", "options_look", "options_move", "options_shoot", "options_invehicle", "options_misc", "options_gamepad", "options_control_defaults" }) if (!strcasecmp(n, p)) return true; return false; }
static bool tab(UiContext &d, const char *name, int k, bool atList)
{
    const bool there = controlsPage(name); const bool go = !there && (k == K_BUTTON_RSHLDR || (k == K_DPAD_RIGHT && !strcasecmp(name, "options_new_pc"))), back = there && (k == K_BUTTON_LSHLDR || (k == K_DPAD_LEFT && atList)); if (!go && !back) return false;
    for (int i = 0; i < 6 && d.openMenuCount; ++i) { const menuDef_t *m = d.menuStack[d.openMenuCount - 1].menu; if (!m || !m->window.name || strncasecmp(m->window.name, "options_", 8)) break; Menus_CloseByName(0, &d, m->window.name); }
    Menus_OpenByName(0, &d, go ? "options_controls_new_pc" : "options_new_pc"); if (go) Menus_OpenByName(0, &d, "options_gamepad"); printf("VITA menu: tab %s\n", go ? "controls" : "settings"); return true;
}
static bool s_refused; static bool playable(const char *map) { char p[96]; snprintf(p, sizeof p, "ux0:data/blackops/gfx/%s.pak", map); if (FILE *f = fopen(p, "rb")) { fclose(f); return true; } return false; }
static void notice(const char *why) { Dvar_SetStringByName("com_errorTitle", (char *)"Notice"); Dvar_SetStringByName("com_errorMessage", (char *)why); Menus_OpenByName(0, &UI_GetInfo(0)->uiDC, "error_popmenu"); }
bool vita_campaign_has(const char *map); bool vita_campaign_there(void); static unsigned s_monkey; bool vita_mp(void); void vita_match_back(void); const char *vita_args(void); // a check: args.txt "+set vita_monkey <n>": the menus get presses by chance (n: which), several a second
bool vita_client_text(const char *t) // what the menus hand to the console: true: done here
{
    while (*t == ' ') ++t; if (g_menuLevel || g_menuOver) printf("VITA menu: says to the console: %.200s%s", t, strchr(t, '\n') ? "" : "\n"); if (s_monkey && (!strncmp(t, "quit", 4) || !strncmp(t, "map ", 4) || !strncmp(t, "devmap ", 7) || !strncmp(t, "cmd mlvl startlevel", 19))) { s_refused = true; return true; } if (g_menuLevel && !strncmp(t, "cmd mlvl startlevel", 19)) if (const char *m = Dvar_GetString("ui_load_level"); !playable(m) && !vita_campaign_has(m)) { printf("VITA menu: %s has no picture\n", m); s_refused = true; return true; }
    if (g_front && vita_online_text(t)) return true; if (g_menuLevel && !g_front && !strncmp(t, "cmd mlvl startmp", 16)) { printf("VITA menu: to the multiplayer game\n"); vita_restart_map("mp"); return true; }
    if (!strncmp(t, "cmd ", 4)) { if (!s_up.put(t + 4)) printf("VITA menu: an answer lost: %s", t); return true; }
    if (g_menuLevel && (!strncmp(t, "vid_restart", 11) || !strncmp(t, "snd_restart", 11))) return true; // the PC's window and sound device
    if (g_menuOver) // the pause menu of a level: each way out starts the program anew, with clean memory
    {
        if (!strncmp(t, "fast_restart", 12) || !strncmp(t, "map_restart", 11)) { if (vita_joined()) { notice("Only the host can start the level again."); return true; } printf("VITA menu: the level from its beginning\n"); if (vita_hosting()) vita_lobby_go(Dvar_GetString("mapname")); else if (com_spCampaign) vita_restart_with(Dvar_GetString("mapname"), "+set vita_back 1"); else vita_restart_map(Dvar_GetString("mapname")); return true; }
        if (!strncmp(t, "disconnect", 10) || !strncmp(t, "startsingleplayer", 17) || !strncmp(t, "quit", 4) || !strncmp(t, "map frontend", 12) || !strncmp(t, "devmap frontend", 15)) { if (vita_mp()) { vita_match_back(); return true; } printf("VITA menu: back to the main menu\n"); if (vita_hosting()) vita_lobby_end(); else vita_restart_alone(); return true; }
        if (!strncmp(t, "fade ", 5) || !strncmp(t, "silence", 7) || !strncmp(t, "vid_restart", 11) || !strncmp(t, "snd_restart", 11)) return true;
    }
    if (g_menuLevel && !strncmp(t, "quit", 4)) { printf("VITA menu: leaves\n"); vita_quit(); return true; }
    if (g_menuLevel && !g_front && (!strncmp(t, "map ", 4) || !strncmp(t, "devmap ", 7))) { char m[64] = ""; sscanf(strchr(t, ' '), " %63s", m); if (strcmp(m, "frontend")) { if (!playable(m)) { printf("VITA menu: %s has no picture\n", m); notice("This map is not on the Vita yet."); return true; } printf("VITA menu: starts %s\n", m); vita_restart_map(m); return true; } }
    return false;
}
// SP 0x0082F880 and 0x0082F910 (the engine's base left it out): the level's scripts hear of each menu that opens or closes. They let the player look round from it, start the zombies' music, films and colours.
void vita_menu_told(const char *what, const menuDef_t *m) { if (!g_menuLevel || !m->window.name || !ui_menuLvlNotify || !ui_menuLvlNotify->current.enabled) return; char t[96]; snprintf(t, sizeof t, "mlvl %s %s\n", what, m->window.name); if (!s_up.put(t)) printf("VITA menu: an answer lost: %s", t); }
// Pages of the PC's settings: its graphics settings do not exist here, the port's own list takes their place.
bool vita_menu_opens(const char *menu) { if (!(g_menuLevel || g_menuOver) || !menu) return false; if (g_menuLevel && (g_front ? vita_online_opens(menu) : vita_lobby_opens(menu))) return true; if (!strcasecmp(menu, "options_graphics")) { printf("VITA menu: the list of settings\n"); Menus_OpenByName(0, &UI_GetInfo(0)->uiDC, "options_new_pc"); g_settingsOpen = true; return true; } /* the page has closed itself already */ for (const char *p : { "options_look", "options_move", "options_shoot", "options_invehicle", "options_misc" }) if (!strcasecmp(menu, p)) { Menus_OpenByName(0, &UI_GetInfo(0)->uiDC, "options_gamepad"); notice("That page is for a keyboard and a mouse. The Vita's controls are under Gamepad."); return true; } if (!strcasecmp(menu, "options_voice")) { Menus_OpenByName(0, &UI_GetInfo(0)->uiDC, "options_new_pc"); notice("Voice chat is not on the Vita yet."); return true; } return false; }
// What this port has not yet: the entry stays as it was, the game's own notice box says so.
static bool s_walks; const char *vita_menu_missing(const char *menu, const char *item)
{
    printf("VITA menu: chosen %s in %s\n", item, menu); if (s_walks) fflush(stdout); if (!g_front && !strcasecmp(menu, "main_text")) { if (!strcasecmp(item, "main_button1") && !vita_campaign_there()) return "The files of the campaign are not on the memory card."; if (!strcasecmp(item, "main_button2")) { SceIoStat st; if (sceIoGetstat("ux0:data/blackops/game/zone/Common/ui_mp.ff", &st) < 0) return "The files of the multiplayer game are not on the memory card."; } }
    if (const char *why = g_front ? vita_online_refuses(menu, item) : g_menuLevel ? vita_lobby_refuses(menu, item) : nullptr) return why;
    if (!strcasecmp(menu, "reset_controls_popmenu") && strcasecmp(item, "reset_controls_popmenu_2")) { printf("VITA menu: controls as at first\n"); g_padInvert = g_padSticks = g_padButtons = 0; g_padSense = 1; g_padSave = true; for (const char *c : { "reset_controls_popmenu", "options_control_defaults" }) Menus_CloseByName(0, &UI_GetInfo(0)->uiDC, c); return ""; }
    if (!strcasecmp(menu, "reset_graphics_popmenu") && strcasecmp(item, "reset_graphics_popmenu_2")) { printf("VITA menu: all settings as at first\n"); g_settingsReset = true; for (const char *v : VOLUME) Dvar_SetFloatByName(v, 1); for (const char *c : { "reset_graphics_popmenu", "options_graphics_defaults" }) Menus_CloseByName(0, &UI_GetInfo(0)->uiDC, c); return ""; } return nullptr; // "": done here
}
void vita_menu_notice(const char *why) { notice(why); } bool vita_menu_playable(const char *map) { return playable(map); } // for lobby.cpp
// ---- the pad's keys ----
static std::atomic<unsigned> s_hit, s_tapped; static volatile unsigned s_held; void vita_menu_pad(unsigned buttons, float lx, float ly) // from the picture's thread, each picture
{
    static const struct { unsigned b; int k; } K[] = { { SCE_CTRL_CROSS, K_BUTTON_A }, { SCE_CTRL_CIRCLE, K_BUTTON_B }, { SCE_CTRL_SQUARE, K_BUTTON_X }, { SCE_CTRL_TRIANGLE, K_BUTTON_Y }, { SCE_CTRL_LTRIGGER, K_BUTTON_LSHLDR }, { SCE_CTRL_RTRIGGER, K_BUTTON_RSHLDR }, { SCE_CTRL_SELECT, K_BUTTON_BACK }, { SCE_CTRL_UP, K_DPAD_UP }, { SCE_CTRL_DOWN, K_DPAD_DOWN }, { SCE_CTRL_LEFT, K_DPAD_LEFT }, { SCE_CTRL_RIGHT, K_DPAD_RIGHT } };
    static unsigned old = ~0u; static uint64_t next; unsigned now = 0; for (auto &k : K) if (buttons & k.b) now |= 1u << k.k; if (ly < -0.6f) now |= 1u << K_DPAD_UP; if (ly > 0.6f) now |= 1u << K_DPAD_DOWN; if (lx < -0.6f) now |= 1u << K_DPAD_LEFT; if (lx > 0.6f) now |= 1u << K_DPAD_RIGHT;
    s_held = (buttons & SCE_CTRL_LTRIGGER ? 1 : 0) | (buttons & SCE_CTRL_RTRIGGER ? 2 : 0); s_tapped |= s_held;
    const unsigned ways = 1u << K_DPAD_UP | 1u << K_DPAD_DOWN | 1u << K_DPAD_LEFT | 1u << K_DPAD_RIGHT; unsigned hit = now & ~old; const uint64_t t = vita_now_us(); if (hit & ways) next = t + 400000; else if (now & ways && t > next) hit |= now & ways, next = t + 120000; old = now; s_hit |= hit;
}
// The multiplayer game's pages (and the pages over a game) are the PC's, made for the mouse: a finger is the mouse, its touch the click.
static std::atomic<unsigned> s_finger; void vita_menu_touch(bool down, int x, int y) { static bool was; if (down) s_finger = 1u << 31 | (was ? 0 : 1u << 30) | (unsigned)(x & 0x3ff) << 10 | (y & 0x3ff); else if (was) s_finger = s_finger | 1u << 29; was = down; } // from the picture's thread
static void pressed(const menuDef_t *m);
static void finger(UiContext &d)
{
    const unsigned f = s_finger.exchange(0); static bool held; if (!(f >> 31 | f >> 29 & 1)) return; if (f >> 31) { const int x = f >> 10 & 0x3ff, y = f & 0x3ff; UI_MouseEvent(0, x, y); if (!held) { extern int mouseLocationX, mouseLocationY; mouseLocationX = mouseLocationY = (int)0x80000000; /* else the first one, and one at the same place on another page, is taken for a mouse that lies still */ UI_MouseEvent(0, x, y); held = true; if (d.openMenuCount) pressed(d.menuStack[d.openMenuCount - 1].menu); UI_KeyEvent(0, K_MOUSE1, 1); static int said; if (said++ < 40) printf("VITA menu: a finger at %d %d\n", x, y); } }
    if (f >> 29 & 1 && held) held = false, UI_KeyEvent(0, K_MOUSE1, 0);
}
static bool place(const itemDef_s *e, float r[4]) { const rectDef_s &w = e->window.rect; r[0] = w.x; r[1] = w.y; r[2] = w.w; r[3] = w.h; ScrPlace_ApplyRect(&scrPlaceView[0], &r[0], &r[1], &r[2], &r[3], w.horzAlign, w.vertAlign); return r[2] > 1 && r[3] > 1 && r[0] + r[2] > 0 && r[1] + r[3] > 0 && r[0] < 960 && r[1] < 544; }
// Pages for the mouse (the Server Browser, the tabs of Combat Record and the Leaderboards): most of what can be clicked there has no words for being reached. The pad stops at it all the same, with a frame around it.
static bool clicked(const itemDef_s *e) { if (e->type == 4) return true; for (const GenericEventHandler *v = e->type == 3 ? e->onEvent : nullptr; v; v = v->next) if (!strcasecmp(v->name, "action")) return true; return false; }
static bool answers(itemDef_s *e) { return Item_HasFocusEvent(0, &UI_GetInfo(0)->uiDC, e); }
static bool mouseOnly(const menuDef_t *m) { static const menuDef_t *was; static bool is; if (m != was) { was = m; int a = 0, b = 0; for (int i = 0; m && i < m->itemCount; ++i) { itemDef_s *e = m->items[i]; if (e->type == 4) continue; if (answers(e)) ++b; else a += clicked(e); } is = a > 3 && b * 7 < a; } return is; }
static bool pageKey(const menuDef_t *m, int key) { for (const ItemKeyHandler *h = m->onKey; h; h = h->next) if (h->key == key) return true; return false; }
static bool takes(itemDef_s *e) { return !(e->window.staticFlags & 0x100000) && e->type != 1 && (answers(e) || (vita_mp() && e->dvar && Item_IsTextField(e)) || (mouseOnly(e->parent) && clicked(e))) && (e->window.dynamicFlags[0] & 0x4004) && Item_IsVisible(0, 0, e) && (!(e->dvarFlags & 3) || Item_EnableShowViaDvar(e, 1)); }
static itemDef_s *lit(const menuDef_t *m) { itemDef_s *o = nullptr; for (int i = 0; i < m->itemCount; ++i) if (m->items[i]->window.dynamicFlags[0] & 2) o = m->items[i]; return o; }
static itemDef_s *highest(const menuDef_t *m) { itemDef_s *o = nullptr; float at = 1e9f, r[4]; for (int i = 0; i < m->itemCount; ++i) { itemDef_s *e = m->items[i]; if (!takes(e) || !place(e, r)) continue; const float v = r[1] * 4 + r[0] - (mouseOnly(m) && (e->type == 4 || answers(e)) ? 1e6f : 0); if (v < at) at = v, o = e; } return o; }
// A tab pressed on a page for the mouse opens another page with the same tabs: the pad stays at that tab.
static float s_tab[4]; static uint64_t s_tabAt; static void pressed(const menuDef_t *m) { s_tabAt = 0; if (!m || !vita_mp() || !mouseOnly(m)) return; if (const itemDef_s *e = lit(m); e && place(e, s_tab)) s_tabAt = vita_now_us(); }
static bool pageKey(const menuDef_t *m, int k);
static itemDef_s *sameTab(const menuDef_t *m) { if (pageKey(m, 157)) return nullptr; /* left and right turn its tabs: the pad belongs in the list */ if (!s_tabAt || vita_now_us() - s_tabAt > 2000000 || !mouseOnly(m)) return nullptr; float r[4]; for (int i = 0; i < m->itemCount; ++i) if (itemDef_s *e = m->items[i]; takes(e) && place(e, r) && fabsf(r[0] - s_tab[0]) < 2 && fabsf(r[1] - s_tab[1]) < 2 && fabsf(r[2] - s_tab[2]) < 2) return e; return nullptr; }
static bool still(UiContext &d, const menuDef_t *m) { return !(m->window.dynamicFlags[0] & 0xE2000) && !Menu_ItemsAreAnimating(0, &d, (menuDef_t *)m); }
static bool go(UiContext &d, itemDef_s *e) { return e && Item_SetFocus(0, &d, e, d.cursor.x, d.cursor.y); }
// The nearest entry above, below, left or right; at the end of a column its other end.
static bool step(UiContext &d, const menuDef_t *m, int k)
{
    itemDef_s *o = lit(m); if (!o || (mouseOnly(m) && !takes(o))) return go(d, highest(m)); float a[4]; if (!place(o, a)) return false; const bool up = k == K_DPAD_UP, down = k == K_DPAD_DOWN, across = !up && !down; const int s = across ? 0 : 1, c = 1 - s; const float way = up || k == K_DPAD_LEFT ? -1 : 1; itemDef_s *best = nullptr, *end = nullptr; float bestAt = 1e9f, farAt = -1e9f;
    for (int i = 0; i < m->itemCount; ++i)
    {
        itemDef_s *e = m->items[i]; float b[4]; if (e == o || !takes(e) || !place(e, b)) continue; const float on = way * (b[s] + b[s + 2] / 2 - a[s] - a[s + 2] / 2), gap = fmaxf(0, fmaxf(b[c] - a[c] - a[c + 2], a[c] - b[c] - b[c + 2]));
        if (on > 3) { const float v = on + gap * 3 + fabsf(b[c] - a[c]) * 0.05f; if (v < bestAt) bestAt = v, best = e; } else if (!across && on < -3 && -on - gap * 6 > farAt) farAt = -on - gap * 6, end = e;
    }
    return go(d, best ? best : end);
}
// ---- begin ----
void vita_ui3d_begin(void) { if (g_ui3dStatus.initialized) return; g_ui3dStatus.width = 1024; g_ui3dStatus.height = 1024; g_ui3dStatus.initialized = true; for (int i = 0; i < 6; ++i) R_UI3D_SetupTextureWindow(i, 0, 0, 0, 0); }
void vita_ui3d_say(int i, float x, float y, float w, float h) { printf("VITA menu: window %d at %g %g, %g x %g\n", i, x, y, w, h); }
static bool have(const char *list) { Sys_EnterCriticalSection(CRITSECT_DBHASH); const bool b = DB_FindXAssetEntry(ASSET_TYPE_MENULIST, list) != nullptr; Sys_LeaveCriticalSection(CRITSECT_DBHASH); return b; }
static bool begin(void) // UI_InitUIInfos and UI_LoadIngameMenus with the lists of the campaign's and zombies' program
{
    uiInfo_s *u = UI_GetInfo(0); UiContext &d = u->uiDC; d.contextIndex = 0; u->allowScriptMenuResponse = 1; if (g_menuLevel && !g_front) vita_lobby_begin(); Menu_Setup(&d); d.screenWidth = 960; d.screenHeight = 544; d.screenAspect = 960 / 544.0f; d.bias = (960 - 544 * 1.3333334f) / 2;
    static const char *const SOLO[] = { "ui/code.txt", "ui/menus.txt", "ui/patch_menus.txt", "ui/ingame.txt", "ui/ingame_options.txt" }, *const MATCH[] = { "ui_mp/patch.txt", "ui_mp/code.txt", "ui_mp/ingame.txt", "ui_mp/menus.txt", "ui/ingame_options.txt" }; for (const char *l : vita_mp() ? MATCH : SOLO) { const bool b = have(l); if (MenuList *m = b ? UI_LoadMenus(l, 3) : nullptr) UI_AddMenuList(0, &d, m, 1); printf("VITA menu: %s %s, %d menus\n", l, b ? "read" : "not there", d.menuCount); } if (vita_mp() && !g_front) { int n = 0; for (int i = 0; i < 32; ++i) if (const char *p = CL_GetConfigString(2548 + i); *p) { char f[96]; snprintf(f, sizeof f, "ui_mp/scriptmenus/%s.menu", p); if (have(f)) n += Load_ScriptMenu(0, p, 7); else printf("VITA menu: no page %s\n", p); } printf("VITA menu: %d pages of the scripts\n", n); }
    Menus_CloseAll(0, &d); return d.menuCount > 0;
}
// START in a level: the game's own pause menu (UI_SetActiveMenu, UIMENU_INGAME). True while it is open.
static unsigned walk(const UiContext &d);
static bool over(UiContext &d)
{
    if (!g_menuOver && !g_menuLevel) walk(d); /* as in match() */ static int read; if (g_pauseAsk)
    {
        g_pauseAsk = false; const gclient_s *me = g_entities[g_me].client; if (g_menuOver) Menus_CloseAll(0, &d), printf("VITA menu: START closes the pause menu\n"); else if (me && me->ps.pm_type != 5 && level.time > 1000)
        {
            if (!read) read = begin() ? 1 : 2; if (read == 1 && Menus_OpenByName(0, &d, "pausedmenu")) { Key_SetCatcher(0, 16); UI_GetInfo(0)->currentMenuType = UIMENU_INGAME; g_menuOver = true; s_hit = 0; printf("VITA menu: the pause menu, at %.1f s\n", level.time * 0.001f); } else printf("VITA menu: no pause menu\n");
        }
    }
    if (g_menuOver && !d.openMenuCount) { g_menuOver = g_menuOpen = false; UI_GetInfo(0)->currentMenuType = UIMENU_NONE; Key_RemoveCatcher(0, -17); printf("VITA menu: back to the game\n"); } return g_menuOver;
}
// A match of multiplayer: the level's scripts open and close its pages (team, class), START the one they named for it (g_scriptMainMenu). The match goes on behind them, as in the original.
void __cdecl CG_CheckOpenWaitingScriptMenu(int localClientNum);
bool g_menuMatch; // the pages of a match are there
static unsigned walk(const UiContext &d);
void vita_class_names(void); // front.cpp
static bool match(UiContext &d)
{
    static int read; if (!read) read = begin() ? 1 : 2, vita_class_names(), g_menuMatch = read == 1; if (read == 2) { g_pauseAsk = false; return false; } CG_CheckOpenWaitingScriptMenu(0);
    if (g_pauseAsk) { g_pauseAsk = false; const gclient_s *me = g_entities[g_me].client; if (g_menuOver) s_hit |= 1u << K_BUTTON_B; else if (me && me->ps.pm_type != 5 && level.time > 1000) UI_SetActiveMenu(0, UIMENU_INGAME); }
    if (!g_menuOver) walk(d); /* a test's plan: its waits and START go on without a page */
    if (!d.openMenuCount && Key_IsCatcherActive(0, 16)) UI_SetActiveMenu(0, UIMENU_NONE); const bool open = d.openMenuCount && Key_IsCatcherActive(0, 16);
    if (open != g_menuOver) { if (open) s_hit = 0; else g_menuOpen = false; printf("VITA menu: %s, at %.1f s\n", open ? "a page over the match" : "back to the match", level.time * 0.001f); } return g_menuOver = open;
}
void __cdecl UI_DumpMenu_f(); // ui_utils.cpp
// For checks in the emulator: ux0:data/blackops/fakemenu.txt, lines "page entry": on that page the way goes down to that entry and cross is pressed ("-": at once; "#7": the entry of that number); "key 13": that key; "wait 5": seconds; "touch 300,200": a finger there; "text abc": what the keyboard will give next; "start -": the START button. Returns the keys.
static unsigned walk(const UiContext &d)
{
    static struct { char page[40], item[40]; } plan[64]; static int plans = -1, at, tries; static uint64_t next; if (plans < 0) { plans = 0; if (FILE *f = fopen("ux0:data/blackops/fakemenu.txt", "r")) { while (plans < 64 && fscanf(f, "%39s %39s", plan[plans].page, plan[plans].item) == 2) ++plans; fclose(f); s_walks = true; } }
    if (at >= plans || (!g_front && level.time < 2500)) return 0; const uint64_t t = vita_now_us(); if (t < next) return 0; auto &p = plan[at]; next = t + 250000; if (!strcmp(p.page, "wait")) { next = t + (uint64_t)(atof(p.item) * 1e6); ++at; return 0; } if (!strcmp(p.page, "text")) { vita_ime_fake(p.item); ++at; return 0; } if (!strcmp(p.page, "touch")) { int x, y; if (sscanf(p.item, "%d,%d", &x, &y) == 2) { vita_menu_touch(true, x, y); vita_menu_touch(false, x, y); } ++at; return 0; } if (!strcmp(p.page, "dump")) // what the open pages hold
    {
        ++at; if (*p.item != 'a' && *p.item != '-') { char t[64]; snprintf(t, sizeof t, "bo1_dumpmenu %s", p.item); Cmd_TokenizeString(t); UI_DumpMenu_f(); Cmd_EndTokenizedString(); return 0; } for (int k = 0; k < d.openMenuCount; ++k) { const menuDef_t *m = d.menuStack[k].menu; printf("VITA page %s: %d entries, at %g %g\n", m->window.name, m->itemCount, m->window.rect.x, m->window.rect.y); if (k == d.openMenuCount - 1 || *p.item == 'a') for (int i = 0; i < m->itemCount; ++i) { itemDef_s *e = m->items[i]; const listBoxDef_s *l = e->dataType == 4 ? Item_GetListBoxDef(e) : nullptr; const textDef_s *x = Item_IsTextDefType(e) ? Item_GetTextDef(e) : nullptr; printf("VITA page %3d %c%c type %2d %-24s %6.1f %6.1f %5.1f x %5.1f own %d text \"%.60s\" dvar %s", i, e->window.dynamicFlags[0] & 2 ? '>' : ' ', e->window.dynamicFlags[0] & 4 ? 'v' : ' ', e->type, e->window.name ? e->window.name : "-", e->window.rect.x, e->window.rect.y, e->window.rect.w, e->window.rect.h, e->window.ownerDraw, x && x->text ? x->text : "", e->dvar ? e->dvar : "-"); if (l) { printf(" LIST %g, %d columns of %g x %g:", l->special, l->numColumns, l->elementWidth, l->elementHeight); for (int c = 0; c < l->numColumns && c < 16; ++c) printf(" %g+%g", l->columnInfo[c].rect.x, l->columnInfo[c].rect.w); } puts(""); } } return 0;
    }
    if (!strcmp(p.page, "start")) { ++at; next = t + 800000; g_pauseAsk = true; return 0; }
    if (!strcmp(p.page, "key")) { ++at; next = t + 800000; return 1u << atoi(p.item); }
    const menuDef_t *m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; if (!m || !m->window.name || strcasecmp(m->window.name, p.page)) { if (++tries == 80) printf("VITA walk: waits for %s, there is %s\n", p.page, m && m->window.name ? m->window.name : "-"); return !strcasecmp(p.page, "main_text") && tries % 8 == 7 ? 1u << K_DPAD_DOWN : 0; }
    int n = -1; for (int i = 0; i < m->itemCount; ++i) if (m->items[i]->window.dynamicFlags[0] & 2) n = i; const char *o = n >= 0 && m->items[n]->window.name ? m->items[n]->window.name : ""; const bool here = *p.item == '-' || (*p.item == '#' ? n == atoi(p.item + 1) : !strcasecmp(o, p.item));
    if (here) { printf("VITA walk: %s, %s\n", p.page, o); ++at; tries = 0; next = t + 1000000; return 1u << K_BUTTON_A; } if (vita_mp()) { for (int i = 0; i < m->itemCount; ++i) if (*p.item == '#' ? i == atoi(p.item + 1) : m->items[i]->window.name && !strcasecmp(m->items[i]->window.name, p.item)) go(const_cast<UiContext &>(d), m->items[i]); } if (++tries == 60) { printf("VITA walk: %s has no entry %s (at %d %s of %d)\n", p.page, p.item, n, o, m->itemCount); at = plans; } return vita_mp() ? 0 : 1u << K_DPAD_DOWN;
}
// ---- each step, on the engine's thread, while the display's list is open ----
static int s_fresh;
// A field to write in: the Vita's keyboard comes up, its text goes to the field and is accepted there as with Enter.
extern itemDef_s *g_editItem;
static bool field(void) // true: the keyboard is up
{
    static bool asked; if (asked)
    {
        char t[64]; const int r = vita_ime_result(t, sizeof t); if (!r) return true; asked = false; itemDef_s *e = g_editItem; if (r > 0 && g_editingField && e && e->dvar) { if (e->type == 14) for (char *c = t; *c; ++c) *c = toupper(*c); Dvar_SetFromStringByName(e->dvar, t); UI_KeyEvent(0, 13, 1); UI_KeyEvent(0, 13, 0); } g_editingField = 0; g_editItem = nullptr; return true;
    }
    if (!g_editingField || !g_editItem || !g_editItem->dvar) return false; itemDef_s *e = g_editItem; const editFieldDef_s *f = Item_GetEditFieldDef(e); const textDef_s *x = Item_GetTextDef(e); char title[64]; snprintf(title, sizeof title, "%s", x && x->text && *x->text ? UI_SafeTranslateString(x->text + (*x->text == '@')) : ""); if (char *c = strrchr(title, ':')) *c = 0;
    asked = vita_ime_open(title, Dvar_GetVariantString(e->dvar), f ? f->maxChars : 0, strstr(e->dvar, "password") != nullptr, e->type == 7); printf("VITA menu: writes %s\n", e->dvar); return asked;
}
void vita_menu_step(void)
{
    if (s_state == 2) return; if (!s_state) { g_menuLevel = g_front || Com_IsSPFrontEndRunning(); s_state = !g_menuLevel ? (int)LEVEL : begin() ? 1 : 2; if (g_front) printf("VITA menu: the multiplayer game's main menu: %d\n", s_state == 1 && UI_SetActiveMenu(0, UIMENU_MAIN)); if (s_state == 2) return; }
    uiInfo_s *u = UI_GetInfo(0); UiContext &d = u->uiDC; UI_UpdateTime(0, Sys_Milliseconds()); if (s_state == LEVEL && !(vita_mp() ? match(d) : over(d))) return;
    while (const char *c = s_down.get())
    {
        printf("VITA menu: the level says %s\n", c); Cmd_TokenizeString((char *)c); if (*c == 'b') CG_SP_OpenMainMenuCommand(0); else if (*c == 'Z') CG_SP_CloseMainMenuCommand(0); else if (*c == '<') { snprintf(g_filmName, sizeof g_filmName, "%s", Cmd_Argv(1)); g_filmCircle = atoi(Cmd_Argv(2)) & 2; __sync_synchronize(); ++g_filmTurn; } else if (*c == '.') { *g_filmName = 0; __sync_synchronize(); ++g_filmTurn; } else if (*c == 'I') Dec20_Init(); else if (*c == 'D') Dec20_Attach(0); else if (*c == 'E') Dec20_Exit(0); Cmd_EndTokenizedString();
    }
    controls(); Dec20_Update(); { const unsigned h = s_held | s_tapped.exchange(0); playerKeys[0].keys[K_BUTTON_LTRIG].down = h & 1; playerKeys[0].keys[K_BUTTON_RTRIG].down = h >> 1 & 1; } // ButtonPressed in the level's scripts: breaking out of the chair
    if (s_refused) { s_refused = false; Menus_CloseByName(0, &d, "dummy_menu"); Menus_OpenByName(0, &d, "levels_zombie"); notice("This map is not on the Vita yet."); } // the menu waited for the map already: back to the list
    if (g_front || g_menuOver) finger(d); unsigned hit = s_hit.exchange(0); if (const unsigned w = walk(d); s_walks) hit = w; /* a test's own plan: no other keys */ if (g_menuLevel) hit = g_front ? vita_online_step(d, hit) : vita_lobby_step(d, hit); if (field()) hit = 0; static int keys; { static bool asked; if (!asked) { asked = true; if (const char *a = strstr(vita_args(), "vita_monkey ")) s_monkey = strtoul(a + 12, nullptr, 10) * 2 + 1; } }
    if (s_monkey && vita_menu_ms() > 3000 && level.framenum % 2 == 0)
    {
        static const int K[16] = { K_BUTTON_A, K_BUTTON_A, K_BUTTON_A, K_BUTTON_A, K_BUTTON_A, K_DPAD_DOWN, K_DPAD_DOWN, K_DPAD_DOWN, K_DPAD_UP, K_DPAD_LEFT, K_DPAD_RIGHT, K_DPAD_RIGHT, K_BUTTON_LSHLDR, K_BUTTON_RSHLDR, K_BUTTON_X, K_BUTTON_B }; s_monkey = s_monkey * 1103515245u + 12345u; int k = K[s_monkey >> 20 & 15]; const menuDef_t *m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; itemDef_s *it = nullptr; if (m) for (int i = 0; i < m->itemCount; ++i) if (m->items[i]->window.dynamicFlags[0] & 2) it = m->items[i];
        if (m && m->window.name && !strcmp(m->window.name, "main_text") && s_monkey >> 26 & 7) k = it && it->window.name && !strcmp(it->window.name, "main_button4") ? K_BUTTON_A : K_DPAD_DOWN; // mostly to the settings
        hit = 1u << k; printf("VITA monkey: %.1f s, %s, at %s (%s): key %d\n", vita_menu_ms() * 0.001f, m && m->window.name ? m->window.name : "-", it && it->window.name ? it->window.name : "-", it ? "item" : "", k); fflush(stdout);
    } if (hit && keys < 40) ++keys, printf("VITA menu: %.1f s: keys %x%s\n", vita_menu_ms() * 0.001f, hit, Key_IsCatcherActive(0, 16) ? "" : ", no menu listens"); g_menuOpen = Key_IsCatcherActive(0, 16 | TERMINAL); static int s_sat = -1; if (!Key_IsCatcherActive(0, TERMINAL)) s_sat = -1; else if (s_sat < 0) s_sat = vita_menu_ms(); if (Key_IsCatcherActive(0, TERMINAL)) { if (vita_menu_ms() - s_sat < 500) hit = 0; /* the press that sat the player down must not count as leaving too */ for (int k = 1; k < 32; ++k) if (hit >> k & 1) { Dec20_KeyEvent(0, k, 1, 0); if (keys < 40) printf("VITA terminal: key %d, now at %s\n", k, Dvar_GetString("ui_keyboard_focus_key")); } } else if (g_menuOpen) for (int k = 1; k < 32; ++k) if (hit >> k & 1)
    {
        // The pages of the Settings hold the list at the left too: right goes from there straight to the page's own first entry.
        const menuDef_t *m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; auto at = [&] { const itemDef_s *o = nullptr; if (m) for (int i = 0; i < m->itemCount; ++i) if (m->items[i]->window.dynamicFlags[0] & 2) o = m->items[i]; return o; };
        if (m && m->window.name && !strncasecmp(m->window.name, "options_", 8)) { const itemDef_s *o = at(); if (tab(d, m->window.name, k, !o || !o->dvar)) continue; }
        if (k == K_DPAD_RIGHT && m && m->window.name && !strncasecmp(m->window.name, "options_", 8) && strcasecmp(m->window.name, "options_new_pc")) if (const itemDef_s *o = at(); !o || !o->dvar) { for (int i = 0; i < 12 && (!(o = at()) || !o->dvar); ++i) UI_KeyEvent(0, K_DPAD_DOWN, 1), UI_KeyEvent(0, K_DPAD_DOWN, 0); continue; }
        if (itemDef_s *o = vita_mp() && m && k == K_BUTTON_A && mouseOnly(m) && !g_editingField ? lit(m) : nullptr; o && o->type == 4) if (const listBoxDef_s *l = Item_GetListBoxDef(o)) { bool twice = false; for (const GenericEventHandler *v = o->onEvent; v; v = v->next) twice |= !strcasecmp(v->name, "doubleClick"); if (twice) { const int n = (int)UI_FeederCount(0, 0, l->special, (listBoxDef_s *)l); if (n > 0) { UI_FeederSelection(0, 0, l->special, l->cursorPos[0] < n ? l->cursorPos[0] : 0); Item_RunEventScript(0, &d, o, "doubleClick"); } continue; } } // the PC's double click on a row
        if (vita_mp() && m && k == K_BUTTON_X && mouseOnly(m) && pageKey(m, 171)) { UI_KeyEvent(0, 171, 1); UI_KeyEvent(0, 171, 0); continue; } // F5
        if (vita_mp() && m && k >= K_DPAD_UP && k <= K_DPAD_RIGHT && !g_editingField)
        {
            itemDef_s *o = lit(m); const bool across = k == K_DPAD_LEFT || k == K_DPAD_RIGHT; if (across && (!o || o->type == 4 || !takes(o)) && pageKey(m, k == K_DPAD_LEFT ? 156 : 157)) { UI_KeyEvent(0, k == K_DPAD_LEFT ? 156 : 157, 1); UI_KeyEvent(0, k == K_DPAD_LEFT ? 156 : 157, 0); continue; } /* the keyboard's arrows: the tab beside this one */ if (!o || (o->type != 4 && (!across || (o->type < 8 || o->type > 11)))) { if (still(d, m)) step(d, m, k); static int said; if (said++ < 60) { itemDef_s *n = lit(m); int at = -1; for (int i = 0; i < m->itemCount; ++i) if (m->items[i] == n) at = i; printf("VITA menu: %s, key %d: to entry %d%s\n", m->window.name, k, at, still(d, m) ? "" : ", it still moves"); if (!still(d, m)) { printf("VITA menu: page flags %x\n", m->window.dynamicFlags[0]); for (int i = 0; i < m->itemCount; ++i) if (const itemDef_s *e = m->items[i]; !e->type && e->animInfo && e->animInfo->animating) printf("VITA menu: entry %d %s is under way: from %d for %d, now %d, visible %d\n", i, e->window.name ? e->window.name : "-", e->animInfo->animStartTime, e->animInfo->animDuration, d.realTime, Item_IsVisible(0, 0, (itemDef_s *)e)); for (int i = 0; i < m->itemCount; ++i) if (m->items[i]->window.dynamicFlags[0] & 0xE2000) printf("VITA menu: entry %d %s flags %x\n", i, m->items[i]->window.name ? m->items[i]->window.name : "-", m->items[i]->window.dynamicFlags[0]); } } continue; } // a value: left and right change it
            if (o->type == 4) { const listBoxDef_s *l = Item_GetListBoxDef(o); const int was = l ? l->cursorPos[0] : 0; UI_KeyEvent(0, k, 1); UI_KeyEvent(0, k, 0); if ((l ? l->cursorPos[0] : 0) == was && lit(m) == o) step(d, m, k); continue; } // at the list's end: on to what is beside it
        }
        if (k == K_BUTTON_A) pressed(m); UI_KeyEvent(0, k, 1); UI_KeyEvent(0, k, 0); if (keys < 40) { m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; const itemDef_s *o = at(); int n = -1; if (m) for (int i = 0; i < m->itemCount; ++i) if (m->items[i] == o) n = i; printf("VITA menu: now at %d of %d, %s, type %d, at %g %g\n", n, m ? m->itemCount : 0, o && o->window.name ? o->window.name : "-", o ? o->type : -1, o ? o->window.rect.x : 0, o ? o->window.rect.y : 0); } }
    if (d.menuCount) Menu_PaintAll(0, &d);
    if (const menuDef_t *p = vita_mp() && d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; p && mouseOnly(p)) if (itemDef_s *e = lit(p); e && e->type == 3 && !answers(e) && clicked(e)) { const rectDef_s &w = e->window.rect; static const float c[4] = { 1, 0.62f, 0.13f, 0.9f }; UI_FillRect(&scrPlaceView[0], w.x - 2, w.y - 1, w.w + 4, 1, w.horzAlign, w.vertAlign, c); UI_FillRect(&scrPlaceView[0], w.x - 2, w.y + w.h, w.w + 4, 1, w.horzAlign, w.vertAlign, c); UI_FillRect(&scrPlaceView[0], w.x - 2, w.y, 1, w.h, w.horzAlign, w.vertAlign, c); UI_FillRect(&scrPlaceView[0], w.x + w.w + 1, w.y, 1, w.h, w.horzAlign, w.vertAlign, c); }
    static int top = -1; const int now = d.openMenuCount ? d.openMenuCount * 1000 : 0; static const menuDef_t *was; const menuDef_t *m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; if (m != was || now != top) { was = m; top = now;
        // A page that opens a second time knows its last entry, but none is lit: on the PC the mouse does that, the pad needs one.
        bool lit = !m; if (m) for (int i = 0; i < m->itemCount; ++i) lit |= m->items[i]->window.dynamicFlags[0] & 2; if (!lit) { menuDef_t *p = (menuDef_t *)m; const int c = Menu_GetCursorItem(0, p); Menu_SetCursorItem(0, p, c > 0 ? c - 1 : -1); Menu_SetNextCursorItem(0, &d, p, 0, 0); }
        s_fresh = vita_mp() && m ? 90 : 0;
        printf("VITA menu: %.1f s: %d open, %s on top, window %d\n", vita_menu_ms() * 0.001f, d.openMenuCount, m && m->window.name ? m->window.name : "-", m ? m->ui3dWindowId : -1); }
    if (s_fresh && m && still(d, m)) // a page opened: the first time it begins at its top entry, not at the file's first (its entries can be seen from the second step on)
    {
        static const menuDef_t *seen[64]; static int n; bool known = false; for (int i = 0; i < n; ++i) known |= seen[i] == m; --s_fresh; if (itemDef_s *t = sameTab(m)) { s_fresh = 0; s_tabAt = 0; if (!known && n < 64) seen[n++] = m; go(d, t); } else if (known) s_fresh = 0; else if (itemDef_s *h = highest(m)) { s_fresh = 0; if (n < 64) seen[n++] = m; const bool went = go(d, h); printf("VITA menu: %s begins at %s, %g %g: %d\n", m->window.name, h->window.name ? h->window.name : "-", h->window.rect.x, h->window.rect.y, went); }
    }
    while (const char *c = s_up.get()) { printf("VITA menu: answers %s", c); if (vita_joined()) { vita_join_say(c); continue; } if (vita_mp() && !strncmp(c, "mr ", 3)) { int page; char say[200]; if (sscanf(c, "mr %*d %d %199[^\n]", &page, say) == 2) { char t[256]; snprintf(t, sizeof t, "mr %d %d %s", sv_serverId_value, page, say); SV_ExecuteClientCommand(&svs.clients[0], t, 1, 0); } continue; } SV_Cmd_TokenizeString((char *)c); ClientCommand(0); SV_Cmd_EndTokenizedString(); }
}
