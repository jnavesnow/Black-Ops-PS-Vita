// vita/campaign.cpp: how far the campaign is. The original keeps it in the player's profile (mis_01: missions done, mis_difficulty: how hard each one was, g_gameskill) and in its last save; here both are on the
// memory card: ux0:data/blackops/campaign.txt and save/<mission>. RESUME GAME, and the way from one mission to the next: each is a program of its own, with clean memory.
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_sp/g_sp_savegame.h>
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <universal/dvar.h>
#include <psp2/io/stat.h>
unsigned int __cdecl Sys_Milliseconds(); extern volatile int g_me; const char *vita_args(void); void vita_restart_map(const char *m); void vita_restart_with(const char *m, const char *args); void vita_restart_alone(void); bool vita_save(const char *path, const void *data, int size); void vita_save_wait(void); void vita_first_return(void);
static const char *const FILE_ = "ux0:data/blackops/campaign.txt"; static char s_last[32]; static bool s_trying; // s_trying: a checkpoint of the card was about to come back when the program ended
static const char *const ORDER[] = { "cuba", "so_narrative1_frontend", "vorkuta", "pentagon", "flashpoint", "so_narrative2_frontend", "khe_sanh", "hue_city", "kowloon", "so_narrative3_frontend", "fullahead", "creek_1", "so_narrative4_frontend", "river", "wmd_sr71", "wmd", "pow", "so_narrative5_frontend", "rebirth", "int_escape", "underwaterbase", "outro" }; // maps/_endmission.gsc
static int place(const char *m) { for (int i = 0; i < (int)ARRAY_COUNT(ORDER); ++i) if (!strcasecmp(m, ORDER[i])) return i; return -1; }
const char *vita_art(const char *map); static bool there(const char *m) { char p[96]; SceIoStat st; snprintf(p, sizeof p, "ux0:data/blackops/game/zone/Common/%s.ff", m); if (sceIoGetstat(p, &st) < 0) return false; snprintf(p, sizeof p, "ux0:data/blackops/gfx/%s.pak", vita_art(m)); return sceIoGetstat(p, &st) >= 0; }
bool vita_campaign_has(const char *map) { for (int i = place(map); i >= 0 && i < (int)ARRAY_COUNT(ORDER); ++i) if (there(ORDER[i])) return true; return false; } // it, or one after it
bool vita_campaign_there(void) { return there(ORDER[0]); }
static void write(void)
{
    char t[256]; const int n = snprintf(t, sizeof t, "mis_01 %d\nmis_difficulty %s\ng_gameskill %d\nlast %s\ntrying %d\n", Dvar_GetInt("mis_01"), Dvar_GetString("mis_difficulty"), Dvar_GetInt("g_gameskill"), *s_last ? s_last : "-", s_trying); vita_save(FILE_, t, n);
}
static void skill(int n) { if (const dvar_s *d = Dvar_FindVar("g_gameskill")) Dvar_SetInt((dvar_s *)d, n); }
static void easy(void) { skill(0); } static void medium(void) { skill(1); } static void hard(void) { skill(2); } static void fu(void) { skill(3); } // SP 0x00663BA0 and beside it
void vita_mission_begin(void);
void vita_campaign_begin(void) // SP 0x00423CC0; with the engine's own settings
{
    if (strstr(vita_args(), "vita_mission 1")) vita_mission_begin();
    static cmd_function_s c[4]; Cmd_AddCommandInternal("difficultyeasy", easy, &c[0]); Cmd_AddCommandInternal("difficultymedium", medium, &c[1]); Cmd_AddCommandInternal("difficultyhard", hard, &c[2]); Cmd_AddCommandInternal("difficultyfu", fu, &c[3]);
    _Dvar_RegisterInt("mis_01", 0, 0, 50, 1, ""); _Dvar_RegisterString("mis_difficulty", "0000000000000000000000000", 1, ""); _Dvar_RegisterBool("mis_cheat", 0, 1, ""); _Dvar_RegisterString("ui_nextMission", "1", 0x1000, ""); _Dvar_RegisterInt("mis_01_unlock", 21, 0, 50, 1, ""); _Dvar_RegisterInt("g_gameskill", 1, 0, 3, 0x1064, "Game difficulty");
    if (FILE *f = fopen(FILE_, "r")) { char a[32], b[32]; while (fscanf(f, "%31s %31s", a, b) == 2) if (!strcmp(a, "mis_01")) Dvar_SetIntByName("mis_01", atoi(b)); else if (!strcmp(a, "mis_difficulty") && strlen(b) == 25) Dvar_SetStringByName("mis_difficulty", b); else if (!strcmp(a, "g_gameskill")) skill(atoi(b)); else if (!strcmp(a, "last") && place(b) >= 0) snprintf(s_last, sizeof s_last, "%s", b); else if (!strcmp(a, "trying")) s_trying = atoi(b); fclose(f); }
    printf("VITA campaign: %d missions done, difficulty %d, last played %s%s\n", Dvar_GetInt("mis_01"), Dvar_GetInt("g_gameskill"), *s_last ? s_last : "none", s_trying ? ", its checkpoint did not come back" : "");
}
bool vita_campaign_saved(void) { return *s_last && there(s_last); }
void vita_campaign_resume(void) { if (!vita_campaign_saved()) return; printf("VITA campaign: goes on with %s\n", s_last); vita_restart_with(s_last, "+set vita_resume 1"); }
// ChangeLevel in a mission, and in the main menu for a mission. What is not on the card is passed over; after the last one the main menu.
bool vita_campaign_go(const char *map)
{
    int i = place(map); if (i < 0) { if (strcasecmp(map, "zombie_pentagon") || strcasecmp(Dvar_GetString("mapname"), "outro")) return false; *s_last = 0; s_trying = false; write(); printf("VITA campaign: after the credits, Five\n"); vita_restart_with(map, "+set bo1_zombies 1 +set zombiefive_norandomchar 1"); return true; } while (i < (int)ARRAY_COUNT(ORDER) && !there(ORDER[i])) printf("VITA campaign: %s is not on the card\n", ORDER[i++]);
    if (i >= (int)ARRAY_COUNT(ORDER)) { vita_restart_alone(); return true; } snprintf(s_last, sizeof s_last, "%s", ORDER[i]); s_trying = false; write(); printf("VITA campaign: on to %s\n", s_last); vita_restart_map(s_last); return true;
}
// ---- while it runs ----
static int s_resume = -1; // 1: the card's checkpoint is in memory, 2: it is asked for, 3: it came back
bool vita_campaign_resuming(void) { return s_resume == 1 || s_resume == 2; }
void vita_campaign_step(void)
{
    if (com_spCampaign)
    {
        const char *map = Dvar_GetString("mapname"); if (strcasecmp(s_last, map) && place(map) >= 0) { snprintf(s_last, sizeof s_last, "%s", map); s_trying = false; write(); }
        if (s_resume < 0) { s_resume = 0; if (strstr(vita_args(), "vita_resume 1")) { if (s_trying) printf("VITA campaign: from the beginning, as the last try did not end well\n"), s_trying = false, write(); else if (G_SP_CheckpointFromCard(map)) s_resume = 1, s_trying = true, write(), vita_save_wait(); } }
        const gentity_s &me = g_entities[g_me]; if (s_resume == 1 && me.client && me.client->sess.sessionState == SESS_STATE_PLAYING && level.time > 500) { s_resume = 2; vita_first_return(); G_SP_WantRestore(); }
        if (s_resume == 2 && G_SP_RecentlyLoaded()) s_resume = 3; if (s_resume == 3 && !G_SP_RecentlyLoaded()) s_resume = 4, s_trying = false, write();
    }
    static int next; const int t = Sys_Milliseconds(); if (t - next < 1000) return; next = t; static int done = -1, how = -1; static char hard_[32]; const int d = Dvar_GetInt("mis_01"), h = Dvar_GetInt("g_gameskill"); const char *s = Dvar_GetString("mis_difficulty");
    if (d == done && h == how && !strcmp(s, hard_)) return; const bool first = done < 0; done = d; how = h; snprintf(hard_, sizeof hard_, "%s", s); if (!first) write();
}
