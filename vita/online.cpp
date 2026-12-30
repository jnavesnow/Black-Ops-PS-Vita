// vita/online.cpp: the multiplayer game's pages for playing with others. The PC's game asks its servers for a list of matches and starts one of its own with "map"; here the matches are Photon's rooms (link.h).
#include "bo1_web_prelude.h"
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <ui/ui_main.h>
#include <ui/ui_shared.h>
#include <ui/ui_utils.h>
#include <ui/ui_server.h>
#include <ui/ui_main_pc.h>
#include <universal/dvar.h>
#include <qcommon/net_chan_mp.h>
#include <client/client.h>
#include <client_mp/cl_main_mp.h>
#include <client_mp/client_mp.h>
#include "platform.h"
#include "menu.h"
#include "link.h"
char __cdecl LiveStats_GetIntPlayerStat(int controllerIndex, int *outInt, const char *statName);
void vita_restart_map(const char *map); void vita_match_start(const char *map, const char *more); void vita_menu_notice(const char *why); bool vita_menu_playable(const char *map); void CL_AnimateUI_f(); void UI_UpdateListboxPos_f(); void CL_SelectStringTableEntryInDvar_f(); void UI_RegisterCmds();
void vita_restart_with(const char *map, const char *args); void vita_loading_go(const char *map, const char *type, const char *args); void vita_match_keep(void); extern volatile bool g_vitaOver;
static void doNothing(void) {}
// ---- a match and its room ----
// What the list shows of a match is in the room's name: M<kind><map><marks><most players><number>.<mode>.<host>. Kinds: r ranked, w wager, u custom, b Combat Training.
enum { LOCKED = 1, HARDCORE = 2, FRIENDLYFIRE = 4, KILLCAM = 8 }; struct Match { char kind, type[12], host[28]; int map, marks, most; };
static const char *const MAPS[] = { "mp_array", "mp_cairo", "mp_cosmodrome", "mp_cracked", "mp_crisis", "mp_duga", "mp_firingrange", "mp_hanoi", "mp_havoc", "mp_mountain", "mp_nuked", "mp_radiation", "mp_russianbase", "mp_villa" }; enum { NMAPS = sizeof MAPS / sizeof *MAPS, ROWS = 32, MOST = 8 };
static int mapOf(const char *m) { for (int i = 0; i < NMAPS; ++i) if (!strcasecmp(MAPS[i], m)) return i; return -1; }
static bool parse(const char *room, Match &m)
{
    unsigned map, marks, most, id; int at = 0; memset(&m, 0, sizeof m); if (sscanf(room, "M%c%2u%1x%1x%4x.%n", &m.kind, &map, &marks, &most, &id, &at) != 5 || !at || !strchr("rwub", m.kind) || map >= NMAPS) return false; const char *dot = strchr(room + at, '.'); if (!dot || dot - room - at >= (int)sizeof m.type) return false;
    memcpy(m.type, room + at, dot - room - at); snprintf(m.host, sizeof m.host, "%s", dot + 1); for (char *c = m.host; *c; ++c) if (*c == '_') *c = ' '; m.map = map; m.marks = marks; m.most = most; return *m.type && *m.host;
}
static void roomName(const Match &m, char *to) // no space, no sign the program's arguments have a use for
{
    char h[28]; int k = 0; for (const char *c = m.host; *c && k < 27; ++c) h[k++] = isalnum((unsigned char)*c) || *c == '-' || *c == '.' ? *c : '_'; h[k] = 0; snprintf(to, 48, "M%c%02d%x%x%04x.%s.%s", m.kind, m.map, m.marks & 15, m.most & 15, (unsigned)(vita_now_us() >> 4) & 0xffff, m.type, h);
}
static unsigned long long number(const char *host) { unsigned long long h = 14695981039346656037ull; for (; *host; ++host) h = (h ^ (unsigned char)tolower(*host)) * 1099511628211ull; return h; } // stands for the server's own number
// ---- the hosts one keeps as favorites, and those one has been with ----
static const char *const KEPT = "ux0:data/blackops/hosts.txt"; static unsigned long long s_kept[2][30]; static int s_keptN[2] = { -1, 0 }; // favorites, recent: the newest first
static void readKept(void) { if (s_keptN[0] >= 0) return; s_keptN[0] = 0; FILE *f = fopen(KEPT, "r"); if (!f) return; char w; unsigned long long h; while (fscanf(f, " %c %llx", &w, &h) == 2) { const int k = w == 'r'; if (s_keptN[k] < 30) s_kept[k][s_keptN[k]++] = h; } fclose(f); }
static bool kept(int k, unsigned long long h) { readKept(); for (int i = 0; i < s_keptN[k]; ++i) if (s_kept[k][i] == h) return true; return false; }
static void keep(int k, unsigned long long h, bool on)
{
    readKept(); int n = 0; for (int i = 0; i < s_keptN[k]; ++i) if (s_kept[k][i] != h) s_kept[k][n++] = s_kept[k][i]; if (on) { if (n == 30) --n; memmove(&s_kept[k][1], &s_kept[k][0], n * sizeof h); s_kept[k][0] = h; ++n; } s_keptN[k] = n;
    if (FILE *f = fopen(KEPT, "w")) { for (int w = 0; w < 2; ++w) for (int i = 0; i < s_keptN[w]; ++i) fprintf(f, "%c %016llx\n", w ? 'r' : 'f', s_kept[w][i]); fclose(f); }
}
void vita_favourite(unsigned __int64 host, bool on) { if (on) { const bool had = kept(0, host); Dvar_SetStringByName("ui_favorite_message", (char *)(had ? "@EXE_FAVORITEINLIST" : "@EXE_FAVORITEADDED")); } keep(0, host, on); } // live_win.cpp
// ---- going there ----
static void say(int kind, const char *name, int v) { if (!Dvar_FindVar(name)) _Dvar_RegisterBool(name, 0, 0, ""); Dvar_SetBoolByName(name, v); (void)kind; }
static void kindOf(char k) { say(0, "xblive_rankedmatch", k == 'r'); say(0, "xblive_privatematch", k == 'u'); say(0, "xblive_wagermatch", k == 'w'); say(0, "xblive_basictraining", k == 'b'); say(0, "onlinegame", 1); }
static bool here(const char *map) { if (vita_menu_playable(map)) return true; static char w[128]; snprintf(w, sizeof w, "The files of %s are not on the memory card.", map); vita_menu_notice(w); return false; }
static void join(const char *room, const Match &m)
{
    if (!here(MAPS[m.map])) return; keep(1, number(m.host), true); kindOf(m.kind); Dvar_SetStringByName("ui_mapname", (char *)MAPS[m.map]); vita_match_keep(); char a[250]; snprintf(a, sizeof a, "+set vita_match 1 +set vita_room %s +set vita_join 1 +set bo1_testclient 0 +set g_gametype %s ", room, m.type);
    printf("VITA online: joins %s, %s, %s\n", m.host, MAPS[m.map], m.type); vita_loading_go(MAPS[m.map], m.type, a);
}
static int setting(const char *n) { return Dvar_FindVar(n) ? Dvar_GetInt(n) : 0; }
static void host(const char *map) // the match the menus have set, and a room for it, where it can be found
{
    if (!here(map)) return; Match m; memset(&m, 0, sizeof m); m.kind = setting("xblive_basictraining") ? 'b' : setting("xblive_wagermatch") ? 'w' : setting("xblive_rankedmatch") ? 'r' : 'u'; m.map = mapOf(map); m.most = MOST; snprintf(m.type, sizeof m.type, "%.11s", Dvar_GetString("g_gametype"));
    const char *n = Dvar_FindVar("sv_hostname") ? Dvar_GetString("sv_hostname") : ""; if (!*n || !strncmp(n, "BlackOps", 8)) { n = vita_link_name(); Dvar_SetStringByName("sv_hostname", (char *)n); /* the name at the scoreboard's foot */ } snprintf(m.host, sizeof m.host, "%.27s", n); const char *p = Dvar_FindVar("g_password") ? Dvar_GetString("g_password") : "";
    m.marks = (*p ? LOCKED : 0) | (setting("scr_hardcore") ? HARDCORE : 0) | (setting("scr_team_fftype") ? FRIENDLYFIRE : 0) | (!Dvar_FindVar("scr_game_allowkillcam") || setting("scr_game_allowkillcam") ? KILLCAM : 0);
    char more[128] = "", room[48]; if (m.map >= 0 && vita_link_can() && !setting("ui_inviteonly")) { roomName(m, room); snprintf(more, sizeof more, "+set vita_room %s +set vita_host %d ", room, MOST); } vita_match_start(map, more);
}
// ---- the list (Server Browser) ----
static char s_room[6][ROWS][48]; static int s_source = -1, s_find; static unsigned s_print; static uint64_t s_since, s_there;
static bool belongs(int source, const Match &m) { switch (source) { case 0: return m.kind == 'u' || m.kind == 'b'; case 1: return m.kind == 'r'; case 2: return m.kind == 'w'; case 3: return kept(0, number(m.host)); case 5: return kept(1, number(m.host)); default: return false; } }
static unsigned print(void) { static link_room L[ROWS]; const int n = vita_link_all(L, ROWS); unsigned h = 2166136261u + n; for (int i = 0; i < n; ++i) { for (const char *c = L[i].name; *c; ++c) h = (h ^ (unsigned char)*c) * 16777619u; h = (h ^ L[i].players) * 16777619u; } return h; }
static void fill(int source)
{
    static link_room L[ROWS]; const int n = vita_link_all(L, ROWS), rtt = vita_link_view().rtt; serverInfo_t *S = nullptr; int *count = nullptr; if (source < 0 || source > 5 || !CL_GetServerList(source, &S, &count) || !S) return; int k = 0; Match m;
    for (int i = 0; i < n && k < ROWS; ++i) if (parse(L[i].name, m) && belongs(source, m))
    {
        serverInfo_t &s = S[k]; memset((void *)&s, 0, sizeof s); s.adr.type = NA_IP; s.adr.ip[0] = 10; s.adr.ip[1] = 66; s.adr.ip[3] = k + 1; snprintf(s.hostName, sizeof s.hostName, "%s", m.host); snprintf(s.mapName, sizeof s.mapName, "%s", MAPS[m.map]); snprintf(s.gameType, sizeof s.gameType, "%s", m.type);
        s.clients = L[i].players; s.maxClients = L[i].max; s.ping = rtt > 0 ? rtt : 1; s.dirty = 1; s.gotInfo = 1; s.bPassword = m.marks & LOCKED ? 1 : 0; s.hardcore = m.marks & HARDCORE ? 1 : 0; s.friendlyfire = m.marks & FRIENDLYFIRE ? 1 : 0; s.killcam = m.marks & KILLCAM ? 1 : 0; s.pure = 1; s.allowAnonymous = 1; s.wagerBet = m.kind == 'w' ? 10 : 0; s.licensetype = m.kind == 'r' || m.kind == 'w' ? 2 : 5; s.bdUserID = number(m.host); memcpy(s_room[source][k++], L[i].name, 48);
    }
    int all = 0, open = 0; for (int i = 0; i < n; ++i) if (parse(L[i].name, m)) ++open, all += L[i].players; Dvar_SetString((dvar_s *)ui_browserPlayerCount, UI_ReplaceConversionInt(UI_SafeTranslateString("PLATFORM_PLAYERS_ONLINE"), all)); Dvar_SetString((dvar_s *)ui_browserDedicatedServerCount, UI_ReplaceConversionInt(UI_SafeTranslateString("PLATFORM_ALL_SERVERS"), open));
    *count = k; printf("VITA online: %d rooms, %d of them in list %d\n", n, k, source);
}
void vita_online_join(int source, int row) { Match m; if (source < 0 || source > 5 || row < 0 || row >= ROWS || !parse(s_room[source][row], m)) return; join(s_room[source][row], m); }
// The page Server Info: the lines the PC shows of a server's answer (ui_main_pc.cpp, serverStatusDvars).
void vita_online_info(int source, int row, serverStatusInfo_s *info)
{
    memset((void *)info, 0, sizeof *info); Match m; const bool ok = source >= 0 && source <= 5 && row >= 0 && row < ROWS && parse(s_room[source][row], m); say(0, "ui_browserShowInfo", ok); if (!ok) return; snprintf(info->text, sizeof info->text, "%d", m.most);
    info->lines[0][0] = "@EXE_SV_INFO_MAXCLIENTS"; info->lines[0][1] = info->text; info->lines[1][0] = "@EXE_SV_INFO_FRIENDLY_FIRE"; info->lines[1][1] = m.marks & FRIENDLYFIRE ? "@EXE_YES" : "@EXE_NO"; info->lines[2][0] = "@EXE_SV_INFO_VOICE"; info->lines[2][1] = "@EXE_NO"; info->numLines = 3;
    Dvar_SetStringByName("ui_serverinfomessagehostname", m.host); Dvar_SetStringByName("ui_mapname", (char *)MAPS[m.map]); Dvar_SetStringByName("ui_gametype", m.type);
}
static void failed(void) { const link_view v = vita_link_view(); static char t[200]; if (!vita_link_can()) snprintf(t, sizeof t, "Playing with others goes over Photon. Its App ID is missing: put it into the file ux0:data/blackops/appid.txt."); else snprintf(t, sizeof t, "Photon cannot be reached. %s", v.error); vita_menu_notice(t); }
static void doFind(void) { s_source = atoi(Cmd_Argv(1)); s_since = vita_now_us(); s_there = 0; if (!vita_link_start()) { s_source = -1; cls.waitdwfindsessionsresponse = 0; failed(); return; } cls.waitdwfindsessionsresponse = 1; }
// Ranked Match and Wager Match: into the fullest one there is; when there is none, one's own is opened, and the others find that.
static void doQuick(void) { if (!vita_link_start()) { failed(); return; } s_find = !strcasecmp(Cmd_Argv(0), "wagermatch") ? 'w' : 'r'; s_since = vita_now_us(); s_there = 0; Dvar_SetStringByName("com_errorTitle", (char *)"@MENU_FILESHARE_SEARCHING"); Dvar_SetStringByName("com_errorMessage", (char *)""); Menus_OpenByName(0, &UI_GetInfo(0)->uiDC, "error_popmenu"); printf("VITA online: looks for a match, %c\n", s_find); }
// The bet is asked for before (CL_QuickMatch_ChooseServer): the page's JOIN GAME runs "quickmatchconnect".
static char s_quickRoom[48], s_quickMap[24], s_quickKind;
void vita_online_quick(void)
{
    const char kind = s_quickKind; s_quickKind = 0; if (!kind) return; Match m; if (*s_quickRoom && parse(s_quickRoom, m)) { join(s_quickRoom, m); return; } kindOf(kind); static const char *const BETS[] = { "gun", "oic", "hlnd", "shrp" }; const unsigned dice = (unsigned)(vita_now_us() >> 3);
    Dvar_SetStringByName("g_gametype", (char *)(kind == 'w' ? BETS[dice / 97 % 4] : "tdm")); if (kind == 'w') { if (!Dvar_FindVar("scr_wagerBet")) _Dvar_RegisterInt("scr_wagerBet", 10, 0, 1000000, 0, ""); Dvar_SetIntByName("scr_wagerBet", 10); } printf("VITA online: no match there, opens one\n"); host(s_quickMap);
}
static void found(void)
{
    static link_room L[ROWS]; const int n = vita_link_all(L, ROWS); const char kind = s_find; s_find = 0; int best = -1; Match m; for (int i = 0; i < n; ++i) if (parse(L[i].name, m) && m.kind == kind && L[i].players < L[i].max && !(m.marks & LOCKED) && vita_menu_playable(MAPS[m.map]) && (best < 0 || L[i].players > L[best].players)) best = i;
    *s_quickRoom = 0; if (best >= 0) snprintf(s_quickRoom, sizeof s_quickRoom, "%s", L[best].name); else { int have[NMAPS], k = 0; for (int i = 0; i < NMAPS; ++i) if (vita_menu_playable(MAPS[i])) have[k++] = i; if (!k) return; snprintf(s_quickMap, sizeof s_quickMap, "%s", MAPS[have[(unsigned)(vita_now_us() >> 3) % k]]); }
    s_quickKind = kind; if (kind != 'w') { vita_online_quick(); return; } int points = 0; LiveStats_GetIntPlayerStat(0, &points, "CODPOINTS"); Dvar_SetIntByName("ui_wagerbet", 10); uiInfo_s *u = UI_GetInfo(0); Menus_CloseByName(0, &u->uiDC, "error_popmenu"); Menus_OpenByName(0, &u->uiDC, points < 10 ? "WagerDeadBeat" : "QuickWagerConfirmation");
}
void vita_online_begin(void)
{
    static cmd_function_s mem[40]; int n = 0; if (!Cmd_FindCommand("openmenu")) UI_RegisterCmds();
    static const struct { const char *name; void (*f)(void); } O[] = { { "ui_animate", CL_AnimateUI_f }, { "updateListboxPos", UI_UpdateListboxPos_f }, { "selectStringTableEntryInDvar", CL_SelectStringTableEntryInDvar_f }, { "endsplitscreensignin", doNothing }, { "xupdatepartystate", doNothing }, { "xstopprivateparty", doNothing }, { "xstartprivateparty", doNothing }, { "check_chat_input", doNothing }, { "findservers", doFind }, { "quickmatch", doQuick }, { "wagermatch", doQuick } };
    for (auto &o : O) { const bool ours = o.f == doFind || o.f == doQuick; if (ours && Cmd_FindCommand(o.name)) Cmd_RemoveCommand(o.name); /* the PC asks its servers */ if (!Cmd_FindCommand(o.name)) Cmd_AddCommandInternal(o.name, o.f, &mem[n++]); }
}
// What the menus hand to the console; true: done here.
bool vita_online_text(const char *t)
{
    const char *m = !strncmp(t, "map ", 4) ? t : strstr(t, "; map "); if (m) { char name[64] = ""; sscanf(strstr(m, "map ") + 4, "%63s", name); host(name); return true; }
    if (!strncasecmp(t, "startSingleplayer", 17)) { vita_restart_map("frontend"); return true; }
    if (!strncasecmp(t, "vid_restart", 11) || !strncasecmp(t, "snd_restart", 11)) return true;
    return false;
}
// Pages that cannot work here: the PC gets what they show from Activision's servers. Refused at the button, before the page it stands on closes.
static const char *away(const char *menu)
{
    if (!strcasecmp(menu, "emblem_edit")) return "The emblem editor is not on the Vita yet.";
    for (const char *p : { "menu_leaderboard", "menu_playercards_lb", "menu_fileshare_", "fileshare_", "menu_community" }) if (!strncasecmp(menu, p, strlen(p))) return "This page shows what Activision's servers keep for the PC. The Vita does not use them.";
    return nullptr;
}
const char *vita_online_refuses(const char *menu, const char *item)
{
    const UiContext &d = UI_GetInfo(0)->uiDC; const menuDef_t *m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; if (!m) return nullptr;
    for (int i = 0; i < m->itemCount; ++i) if (m->items[i]->window.dynamicFlags[0] & 2) for (const GenericEventHandler *h = m->items[i]->onEvent; h; h = h->next) if (!strcasecmp(h->name, "action") && h->eventScript) for (const GenericEventScript *e = h->eventScript; e; e = e->next)
        for (const char *t = e->action; t && (t = strstr(t, "open")); t += 4) { if (t > e->action && t[-1] != ' ' && t[-1] != '"') continue; const char *q = t + 4; if (*q == '"') ++q; if (*q != ' ') continue; while (*q == ' ' || *q == '"') ++q; char to[64]; int n = 0; while (n < 63 && *q && *q != ' ' && *q != '"' && *q != ';') to[n++] = *q++; to[n] = 0; if (const char *why = away(to)) return why; }
    return nullptr;
}
bool vita_online_opens(const char *menu) { if (const char *why = away(menu)) { vita_menu_notice(why); return true; } return false; } // true: not opened

// ---- each step of the menus ----
unsigned vita_online_step(UiContext &d, unsigned hit)
{
    if (g_vitaOver) return 0; if (s_source < 0 && !s_find) return hit; const link_view v = vita_link_view(); const uint64_t now = vita_now_us(); if (v.state != LINK_LOBBY) s_there = 0; else if (!s_there) s_there = now; const bool there = s_there && now - s_there > 1000000 /* the list comes right after one is let in */, late = v.refused || (!there && now - s_since > 15000000);
    if (s_find) { if (!Menu_IsMenuOpenAndVisible(0, "error_popmenu")) s_find = 0, printf("VITA online: no longer looks\n"); else if (late) { s_find = 0; Menus_CloseByName(0, &d, "error_popmenu"); failed(); } else if (there) { Menus_CloseByName(0, &d, "error_popmenu"); found(); } return hit; }
    if (cls.waitdwfindsessionsresponse) { if (there) fill(s_source), s_print = print(), cls.waitdwfindsessionsresponse = 0, UI_DoServerRefresh(0, UI_GetInfo(0)); else if (late) cls.waitdwfindsessionsresponse = 0, s_source = -1, failed(); return hit; }
    bool open = false; for (int i = 0; i < d.openMenuCount; ++i) open |= !strncasecmp(d.menuStack[i].menu->window.name, "server_browser", 14); if (!open) { s_source = -1; return hit; }
    static uint64_t next; if (!there || now < next || s_source != ui_netSource->current.integer) return hit; next = now + 1000000; const unsigned p = print(); if (p == s_print) return hit; s_print = p; // somebody opened or left a match: the list anew, the same one stays chosen
    auto &S = sharedUiInfo.serverStatus; char was[48] = ""; if (S.currentServer >= 0 && S.currentServer < S.numDisplayServers && S.displayServers[S.currentServer] < ROWS) memcpy(was, s_room[s_source][S.displayServers[S.currentServer]], 48); fill(s_source); UI_BuildServerDisplayList(0, UI_GetInfo(0), 1); for (int i = 0; i < S.numDisplayServers; ++i) if (S.displayServers[i] < ROWS && !strcmp(s_room[s_source][S.displayServers[i]], was)) { S.currentServer = i; Menu_SetFeederSelection(0, &d, 0, 2, i, nullptr); break; } return hit;
}
