// vita/front.cpp: the multiplayer game's own main menu (ui_mp.ff). It has no level: the engine starts with the multiplayer game's files and without a map, the menus are drawn over their own pictures.
// A match begins as a new program; what the menus have set goes with it through a file, as on the PC both are one program: ux0:data/blackops/match.txt.
#include "bo1_web_prelude.h"
#include <map>
#include <string>
#include <database/database.h>
#include <database/db_registry.h>
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <universal/dvar.h>
#include <psp2/kernel/threadmgr.h>
#include "platform.h"
#include "scene.h"
#include "hud.h"
#include "gfx.h"
#include "menu.h"
#include "join.h"
#include <ui/ui_utils.h>
void UI_LoadCustomMatchGameTypes(); void UI_LoadMaps(); const char *vita_args(void); void vita_restart_with(const char *map, const char *args); void vita_front_sound(void); void vita_online_begin(void); void vita_menu_notice(const char *why); extern "C" void vita_step(const char *what); extern "C" void vita_memory_say(const char *when); extern volatile bool g_vitaOver;
static const char *const FILE_ = "ux0:data/blackops/match.txt"; static std::map<std::string, std::string> s_was;
// ---- what the menus have set ----
// Left at home: what belongs to this program, this machine or the pages themselves.
static bool stays(const char *n)
{
    for (const char *p : { "vita_", "bo1_", "com_", "cl_", "r_", "snd_", "fs_", "net_", "cg_", "con_", "developer", "dedicated", "logfile", "sv_running", "sv_maxclients", "sv_serverid", "mapname", "nextmap", "systemlink", "useFastFile", "gpad_", "input_", "in_", "sys_", "useSvMapPreloading", "ui_bg_", "ui_fly", "ui_show_arrow", "ui_hint", "ui_menuLvl", "ui_animSpeed", "ui_netS", "ui_keyboard", "ui_selected", "ticker", "party_lobby", "party_party", "demo_", "orig_", "temp_", "ui_choice", "ui_lobby", "ui_preview", "ui_version", "ui_flown", "splitscreen", "show_list", "settings_map", "sv_mapRot", "popup_", "invite_", "selected", "playercard" }) if (!strncasecmp(n, p, strlen(p))) return true;
    return false;
}
static std::string value(const dvar_s *d) { const char *v = Dvar_DisplayableValue(d); return v ? v : ""; }
static void note(const dvar_s *d, void *) { if (d->name) s_was[d->name] = value(d); }
static void put(const dvar_s *d, void *to) { if (!d->name || stays(d->name)) return; const std::string v = value(d); bool always = false; for (const char *p : { "bot_", "sv_bot", "scr_", "g_gametype", "ui_gametype", "custom_", "perk_", "class_", "xblive_", "barebones_" }) always |= !strncasecmp(d->name, p, strlen(p)); if (always && v.empty()) return; auto w = s_was.find(d->name); if ((!always && w != s_was.end() && w->second == v) || v.size() > 900 || v.find('\n') != v.npos) return; fprintf((FILE *)to, "%s %s\n", d->name, v.c_str()); }
void vita_match_keep(void) { FILE *f = fopen(FILE_, "w"); if (!f) { printf("VITA front: cannot write %s\n", FILE_); return; } Dvar_ForEach(put, f); fclose(f); }
// Before the map begins (common.cpp, Com_Init), and when this menu is back.
void vita_match_read(void)
{
    if (!g_front && !strstr(vita_args(), "+set vita_match 1")) return; FILE *f = fopen(FILE_, "r"); if (!f) return; static char l[1200]; int n = 0; while (fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; char *v = strchr(l, ' '); if (!v) continue; *v++ = 0; { char t[80]; snprintf(t, sizeof t, "+set %s ", l); if (!g_front && strstr(vita_args(), t)) continue; } Dvar_SetCommand(l, v); ++n; } fclose(f); printf("VITA match: %d settings of the menus\n", n);
}
void vita_match_start(const char *map, const char *more) { vita_match_keep(); char a[250]; snprintf(a, sizeof a, "+set vita_match 1 %s", more); printf("VITA front: starts %s, %s\n", map, Dvar_GetString("g_gametype")); vita_loading_go(map, Dvar_GetString("g_gametype"), a); }
// A match is left or ended: back to the menus, with the settings they gave it.
void vita_match_back(void) { if (g_vitaOver) return; printf("VITA match: back to the menus\n"); vita_net_bye(); vita_restart_with("mp", ""); }
// The names of one's own classes: the original's until they are renamed. In Combat Training a match's page asks for them under another name (cl_cgame_mp.cpp, CL_InitCGame).
void LiveStorage_InitCustomClassesNames(); static std::string names(void) { std::string s; for (int i = 0; i < 10; ++i) s += Dvar_GetVariantString(va(i < 5 ? "customclass%i" : "prestigeclass%i", i % 5 + 1)), s += '|'; return s; }
void vita_class_names(void) { LiveStorage_InitCustomClassesNames(); for (int i = 1; i <= 5; ++i) Dvar_SetCommand(va("offline_customclass%i", i), (char *)Dvar_GetVariantString(va("customclass%i", i))); }
static void renamed(void) { static std::string was; static uint64_t next; const uint64_t t = vita_now_us(); if (t < next) return; next = t + 1000000; const std::string s = names(); if (!was.empty() && s != was) vita_match_keep(); was = s; } // kept at once: nobody has to start a match for it
// ---- the menu's own frame, on the engine's thread ----
void vita_front_step(void)
{
    if (!g_front || g_vitaOver) return; static int state; static uint64_t next, last; const uint64_t now = vita_now_us(); if (state == 2 || now < next) return;
    if (!state)
    {
        state = 2; sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1); vita_step("loading: the menus"); XZoneInfo z[1]; z[0].name = "ui_mp"; z[0].allocFlags = 0x4000000; z[0].freeFlags = 0; DB_LoadXAssets(z, 1, 0); DB_SyncXAssets();
        vita_memory_say("with the menus' files"); vita_online_begin(); if (!vita_front_begin()) { printf("VITA front: the menus cannot begin\n"); return; } UI_LoadCustomMatchGameTypes(); UI_LoadMaps(); /* the beginning of the menus empties their lists */ s_was.clear(); Dvar_ForEach(note, nullptr); vita_match_read(); vita_class_names(); vita_front_sound(); state = 1; last = now; if (const char *w = strstr(vita_args(), "+set vita_why ")) if (const char *t = vita_join_why(atoi(w + 14)); *t) { static char say[200]; snprintf(say, sizeof say, "%s", UI_SafeTranslateString(t)); vita_menu_notice(say); }
    }
    if (!g_scene) return; next = now + 33333; Scene &s = g_scene[g_scenes % SCENES]; vita_front_draw(s.hud); s.at = vita_now_us(); s.span = 33.3f; last = now; __sync_synchronize(); ++g_scenes; (void)last; renamed();
}
