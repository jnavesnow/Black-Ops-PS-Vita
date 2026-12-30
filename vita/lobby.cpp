// The lobby (lobby.h).
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <ui/keycodes.h>
#include <ui/ui_main.h>
#include <ui/ui_shared.h>
#include <ui/ui_shared_obj.h>
#include <ui/ui_utils.h>
#include <universal/com_expressions.h>
#include <universal/com_expressions_eval.h>
#include <universal/dvar.h>
#include <database/database.h>
#include <stringed/stringed_hooks.h>
#include <gfx_d3d/r_material.h>
#include <atomic>
#include "join.h"
#include "link.h"
#include "lobby.h"
#include "platform.h"
extern const char *g_expFunctionNames[457]; extern void(__cdecl *rpnFunctions[480])(const int, itemDef_s *, OperandStack *); void CL_AnimateUI_f(); void UI_UpdateListboxPos_f(); void CL_SelectStringTableEntryInDvar_f(); void UI_RegisterCmds(); bool __cdecl Window_HasFocus(int contextIndex, const windowDef_t *w);
const char *vita_args(void); void vita_restart_with(const char *map, const char *args); void vita_menu_notice(const char *why); bool vita_menu_playable(const char *map); extern bool g_menuLevel, g_front; extern volatile bool g_vitaOver;
enum { ITEM_BUTTON = 3 }; enum { NONE, CUSTOM, SEARCH }; enum { W_HELLO = 2, W_STATE, W_GO }; enum { VERSION = 1, MOST = 4 };
struct Hello { unsigned char version, ready, maps, pad; int score; }; struct State { unsigned char version, map, timer, counting; }; struct Go { unsigned char version, map, players, end; char room[48]; };
static const struct { const char *map, *text, *picture; } MAPS[] = { { "zombie_theater", "MENU_ZOMBIE_THEATER", "preview_zombie_theater" }, { "zombie_pentagon", "MENU_ZOMBIE_PENTAGON", "preview_zombie_pentagon" }, { "zombietron", "MENU_ZOMBIETRON", "preview_zombietron" } }; enum { NMAPS = 3 };
static int s_kind, s_map, s_score; static bool s_host, s_ready, s_asked; static char s_room[48]; static struct { int id, score; unsigned char ready, maps; uint64_t heard; } s_who[8]; static link_view V; static uint64_t s_since, s_goAt; static Go s_go; static int s_list; static struct { char room[48]; int players; } s_rooms[16];
static int mapOf(const char *m) { for (int i = 0; i < NMAPS; ++i) if (!strcasecmp(MAPS[i].map, m)) return i; return 0; }
static unsigned haveMaps(void) { static int h = -1; if (h < 0) { h = 0; for (int i = 0; i < NMAPS; ++i) if (vita_menu_playable(MAPS[i].map)) h |= 1 << i; } return h; }
static bool inRoom(void) { return s_kind && V.state == LINK_ROOM; } static bool master(void) { return inRoom() && V.me == V.host; }
static void *dvar(const char *n) { return (void *)Dvar_FindVar(n); }
static void number(const char *n, int v) { if (!dvar(n)) _Dvar_RegisterInt(n, v, -1000000, 1000000, 0, ""); Dvar_SetIntByName(n, v); } static void flag(const char *n, bool v) { if (!dvar(n)) _Dvar_RegisterBool(n, v, 0, ""); Dvar_SetBoolByName(n, v); } static void word(const char *n, const char *v) { if (!dvar(n)) _Dvar_RegisterString(n, v, 0, ""); Dvar_SetStringByName(n, (char *)v); }
static void leave(void) { if (s_kind) printf("VITA lobby: leaves %s\n", s_room); s_kind = NONE; s_host = s_ready = false; *s_room = 0; memset(s_who, 0, sizeof s_who); if (vita_link_on()) vita_link_room("", 0, false, false); }
static void enter(int kind, const char *room, bool make, bool hidden) { s_kind = kind; s_host = make; s_ready = false; snprintf(s_room, sizeof s_room, "%s", room); s_since = vita_now_us(); memset(s_who, 0, sizeof s_who); vita_link_room(room, MOST, make, hidden); printf("VITA lobby: %s %s\n", make ? "opens" : "goes to", room); }
// ---- what the pages ask ----
static void answer(OperandStack *s, int v) { Operand r; r.dataType = VAL_INT; r.internals.intVal = v; AddOperandToStack(s, &r); } typedef void Fn(const int, itemDef_s *, OperandStack *);
static void qIn(const int, itemDef_s *, OperandStack *s) { answer(s, inRoom()); } static void qHost(const int, itemDef_s *, OperandStack *s) { answer(s, master()); } static void qAlone(const int, itemDef_s *, OperandStack *s) { answer(s, !inRoom() || V.n < 2); }
static void qAlone2(const int, itemDef_s *, OperandStack *s) { Operand o; GetOperand(s, &o); answer(s, !inRoom() || V.n < 2); } static void qYes(const int, itemDef_s *, OperandStack *s) { answer(s, 1); } static void qNo(const int, itemDef_s *, OperandStack *s) { answer(s, 0); } static void qNo2(const int, itemDef_s *, OperandStack *s) { Operand o; GetOperand(s, &o); answer(s, 0); }
static void qOnline(const int, itemDef_s *, OperandStack *s) { answer(s, vita_link_on()); } static void qThere(const int, itemDef_s *, OperandStack *s) { answer(s, V.state == LINK_LOBBY || V.state == LINK_ROOM); }
static void qName(const int, itemDef_s *, OperandStack *s) { Operand r; r.dataType = VAL_STRING; r.internals.string = vita_lobby_pick(2); AddOperandToStack(s, &r); }
// ---- what they order ----
static void doStart(void) { vita_link_start(); } static void doNothing(void) {} static void doStop(void) { leave(); }
static void doHost(void) { char r[48]; snprintf(r, sizeof r, "Z%dc%04x %s", VERSION, (unsigned)(vita_now_us() >> 4) & 0xffff, vita_link_name()); enter(CUSTOM, r, true, Dvar_GetInt("party_privacyStatus") >= 2); }
static void doPrivacy(void) { if (s_kind == CUSTOM && master() && V.n < 2) doHost(); }
static void doSearch(void) { s_kind = SEARCH; s_host = s_ready = false; *s_room = 0; s_since = vita_now_us(); word("ui_mapname", MAPS[s_map].map); word("ui_gametype", "zom"); flag("party_readyButtonVisible", true); number("party_timer", 0); printf("VITA lobby: looks for a match in %s\n", MAPS[s_map].map); }
static void doReady(void) { s_ready = true; flag("party_readyButtonVisible", false); }
static void doJoin(int row)
{
    if (row < 0 || row >= s_list) return; UiContext &d = UI_GetInfo(0)->uiDC; flag("invite_visible", true); flag("menu_xboxlive_buttons_visible", true); flag("ui_friendsListOpen", false); for (const char *m : { "menu_playercard", "menu_friends", "menu_xboxlive_lobby", "menu_xboxlive_privatelobby", "menu_xboxlive" }) Menus_CloseByName(0, &d, m);
    flag("xblive_privatematch", true); char r[48]; snprintf(r, sizeof r, "%s", s_rooms[row].room); leave(); Menus_OpenByName(0, &d, "menu_xboxlive_privatelobby"); enter(CUSTOM, r, false, false);
}
static int rowOf(const char *id) { for (int i = 0; i < s_list; ++i) { char t[16]; snprintf(t, sizeof t, "%d", 100 + i); if (!strcmp(t, id)) return i; } return -1; }
static void doGo(void)
{
    if (!master() || s_goAt) return; const int m = s_kind == SEARCH ? s_map : mapOf(Dvar_GetString("ui_mapname")); for (int i = 0; i < V.n; ++i) if (V.who[i].id != V.me) for (auto &w : s_who) if (w.id == V.who[i].id && !(w.maps >> m & 1)) { static char t[128]; snprintf(t, sizeof t, "%s does not have this map on the memory card.", V.who[i].name); vita_menu_notice(t); return; }
    s_go = Go{ VERSION, (unsigned char)m, (unsigned char)V.n, 0, {} }; { unsigned h = 2166136261u; for (const char *c = s_room; *c; ++c) h = (h ^ (unsigned char)*c) * 16777619u; snprintf(s_go.room, sizeof s_go.room, "Z%dg%08x%04x", VERSION, h, (unsigned)(vita_now_us() >> 10) & 0xffff); } vita_link_close(); vita_link_send(0, W_GO, &s_go, sizeof s_go); s_goAt = vita_now_us() + 700000; printf("VITA lobby: the match starts, %s, %d players\n", MAPS[m].map, V.n);
}
// The console gives some of them on the main thread, in the middle of a step here: they wait for the next one.
enum { O_START, O_STOP, O_HOST, O_SEARCH, O_READY, O_PRIVACY, O_GO, ORDERS }; static std::atomic<unsigned> s_orders; template<int O> static void order(void) { s_orders |= 1u << O; }
static void obey(void) { static void (*const F[ORDERS])(void) = { doStart, doStop, doHost, doSearch, doReady, doPrivacy, doGo }; const unsigned o = s_orders.exchange(0); for (int i = 0; i < ORDERS; ++i) if (o >> i & 1) F[i](); }
void vita_lobby_begin(void)
{
    static cmd_function_s mem[40]; static int n; static const struct { const char *name; void (*f)(void); } orders[] = { { "xsigninlive", order<O_START> }, { "initiateDemonWareConnect", order<O_START> }, { "xstartpartyhost", order<O_HOST> }, { "xstartparty", order<O_SEARCH> }, { "xstopparty", order<O_STOP> }, { "xpartygo", order<O_GO> }, { "xpartyready", order<O_READY> }, { "xsessionupdateprivacy", order<O_PRIVACY> }, { "JoinsessionInProgress", doNothing }, { "ui_animate", CL_AnimateUI_f }, { "updateListboxPos", UI_UpdateListboxPos_f }, { "selectStringTableEntryInDvar", CL_SelectStringTableEntryInDvar_f },
        { "xstartprivateparty", doNothing }, { "xstopprivateparty", doNothing }, { "xupdatepartystate", doNothing }, { "sendInvite", doNothing }, { "disableallbutprimaryclients", doNothing }, { "forcedisableallbutprimaryclients", doNothing }, { "signclientout", doNothing }, { "updategamerprofile", doNothing }, { "SetCategoryFilter", doNothing }, { "SetPrevPlaylist", doNothing }, { "GetPrevPlaylist", doNothing }, { "updateInfoForInGameList", doNothing }, { "check_chat_input", doNothing } };
    if (n) return; if (!Cmd_FindCommand("openmenu")) UI_RegisterCmds(); for (auto &o : orders) { if (Cmd_FindCommand(o.name)) Cmd_RemoveCommand(o.name); Cmd_AddCommandInternal(o.name, o.f, &mem[n++]); }
    static const struct { const char *name; Fn *f; } asks[] = { { "inlobby", qIn }, { "gamehost", qHost }, { "aloneinlobby", qAlone }, { "aloneinlobbyignoresplitscreen", qAlone2 }, { "privatepartyhost", qYes }, { "inprivateparty", qNo }, { "isSignedInToLive", qOnline }, { "isDemonwareFetchingDone", qThere }, { "areStatsFetched", qYes }, { "isguest", qNo }, { "isprimarylocalclient", qYes }, { "hasinvites", qNo }, { "acceptinginvite", qNo }, { "isplayerinvitable", qNo2 }, { "getPlaylistName", qName } };
    for (auto &a : asks) { bool found = false; for (int f = 0; f < 457 && g_expFunctionNames[f]; ++f) if (!strcasecmp(g_expFunctionNames[f], a.name)) rpnFunctions[24 + f] = a.f, found = true; if (!found) printf("VITA lobby: the pages have no %s\n", a.name); }
    for (const char *v : { "party_timerVisible", "xblive_privatematch", "xblive_rankedmatch", "xblive_autojoin", "xblive_clanmatch", "party_teambased", "party_autoteams", "splitscreen", "arcademode", "ui_friendCountNotZero", "ui_friendsListOpen", "ui_playerListOpen", "leaveImmediately", "ui_show_arrow", "party_host", "party_iamhost" }) if (!dvar(v)) flag(v, false); for (const char *v : { "invite_visible", "menu_xboxlive_buttons_visible", "party_readyButtonVisible", "onlinegame" }) if (!dvar(v)) flag(v, true); if (!dvar("category_selected")) flag("category_selected", false);
    if (!dvar("party_privacyStatus")) number("party_privacyStatus", 0); for (const char *v : { "party_maxlocalplayers", "party_maxplayers", "party_readyPercentRequired", "party_timer" }) if (!dvar(v)) number(v, 0); for (const char *v : { "party_lobbyPlayerCount", "party_partyPlayerCount", "selectedPlayerXuid", "selectedFriendName", "ui_hint_text", "ui_lobbypopup", "ui_lobbypopup_text", "next_menu_name", "menu_parent_3d_tv_name" }) if (!dvar(v)) word(v, "");
}
const char *vita_lobby_refuses(const char *menu, const char *item)
{
    if (!strcasecmp(menu, "main_online") && !strcasecmp(item, "online_button1")) { if (!vita_link_start()) return "Playing with others goes over Photon. Its App ID is missing: put it into the file ux0:data/blackops/appid.txt."; V = vita_link_view(); }
    return nullptr;
}
bool vita_lobby_opens(const char *menu) { if (!strcasecmp(menu, "menu_playercard")) { if (Dvar_GetBool("ui_friendsListOpen")) doJoin(rowOf(Dvar_GetString("selectedPlayerXuid"))); return true; } if (!strcasecmp(menu, "menu_leaderboard_waves")) { vita_menu_notice("The leaderboards were kept on the game's own servers. The Vita has none."); return true; } return !strcasecmp(menu, "popup_unlock") || !strcasecmp(menu, "popup_gettingdata"); /* the PC fetched its lists of matches from a server */ }
// ---- their lists: 24 the party (here: this player), 18 the lobby, 32 friends (here: the open matches of others), 77 the matches to look for ----
int vita_lobby_count(int list) { if (!g_menuLevel || g_front) return -1; switch (list) { case 24: return 1; case 18: return inRoom() ? V.n : 0; case 32: flag("ui_friendCountNotZero", s_list > 0); return s_list; case 77: return NMAPS; } return -1; }
static const char *text(const char *name) { return UI_SafeTranslateString(name); }
static const char *title(int map) { char t[64]; snprintf(t, sizeof t, "%s_CAPS", MAPS[map].text); return text(t); }
const char *vita_lobby_cell(int list, int row, int column, bool lit, Material **picture)
{
    if (!g_menuLevel || vita_lobby_count(list) < 0) return nullptr; if (row < 0 || row >= vita_lobby_count(list)) return ""; auto pic = [&](const char *n) { *picture = Material_RegisterHandle((char *)n, 7); return ""; };
    if (list == 77) return column == 1 ? title(row) : column == 0 && lit ? pic("white") : "";
    if (list == 32) { if (column == 0) return pic("white"); if (column == 5) return s_rooms[row].room + 8; if (column == 7) { static char t[64]; int n[2] = { s_rooms[row].players, MOST }; snprintf(t, sizeof t, "%s", UI_ReplaceConversionInts((char *)text("MENU_LOBBYPLAYERCOUNT"), 2, n)); return t; } return ""; }
    const bool room = inRoom(); const int id = list == 24 ? V.me : V.who[row].id; const bool own = list == 24 || id == V.me; int score = own ? s_score : 0, ready = own && s_ready; if (!own) for (auto &w : s_who) if (w.id == id) score = w.score, ready = w.ready;
    switch (column) { case 1: return room && s_kind == SEARCH && list == 18 ? pic(ready ? "menu_lobby_ready" : "menu_lobby_not_ready") : ""; case 2: return pic(own ? "menu_mp_lobby_bar_party" : "menu_mp_lobby_bar_name"); case 3: return lit ? pic("menu_lobby_name_highlight") : ""; case 7: return list == 24 ? vita_link_name() : V.who[row].name; case 8: { static char t[16]; snprintf(t, sizeof t, "%d", score); return t; } } return "";
}
bool vita_lobby_data(int list, int row, const char *field, char **to)
{
    static char t[64]; if (!g_menuLevel || vita_lobby_count(list) < 0) return false; *t = 0; *to = t; const bool name = !strcasecmp(field, "name"); if (row >= 0 && row < vita_lobby_count(list)) { if (list == 32) { if (name) snprintf(t, sizeof t, "%s", s_rooms[row].room + 8); else snprintf(t, sizeof t, "%d", 100 + row); } else if (list == 18) { if (name) snprintf(t, sizeof t, "%s", V.who[row].name); else snprintf(t, sizeof t, "%d", 200 + V.who[row].id); } } return true;
}
bool vita_lobby_select(int list, int row) { if (!g_menuLevel || vita_lobby_count(list) < 0) return false; if (list == 77 && row >= 0 && row < NMAPS) s_map = row, flag("category_selected", false); return true; }
const char *vita_lobby_pick(int what) { if (what == 0) return MAPS[s_map].picture; if (what == 1) return "playlist_coop_zombie"; if (what == 2) return title(s_map); if (what == 4) return text("MENU_ZOMBIE_CAPS"); char t[64]; snprintf(t, sizeof t, "%s_DESC", MAPS[s_map].text); return text(t); }
// ---- the matches of others, the search ----
static void lookRound(void) { char n[32][48]; int p[32]; const int k = vita_link_rooms(n, p, 32); s_list = 0; for (int i = 0; i < k && s_list < 16; ++i) if (n[i][0] == 'Z' && n[i][1] == '0' + VERSION && n[i][2] == 'c' && strlen(n[i]) > 8) { memcpy(s_rooms[s_list].room, n[i], 48); s_rooms[s_list++].players = p[i]; } }
static void search(uint64_t now) // in the lobby: the first open match of this map, else one of its own. Their names are counted through, so two who begin at the same moment meet in one
{
    static uint64_t next; static int turn; if (V.state != LINK_LOBBY || now < next) return; if (now - s_since < 1200000) { turn = 0; return; } /* the list has to come first */ next = now + 1600000; char n[32][48], own[8], r[48]; int p[32]; const int k = vita_link_rooms(n, p, 32); snprintf(own, sizeof own, "Z%dm%d-", VERSION, s_map);
    for (int i = 0; i < k; ++i) if (!strncmp(n[i], own, strlen(own))) { const uint64_t s = s_since; enter(SEARCH, n[i], false, false); s_since = s; return; } snprintf(r, sizeof r, "%s%d", own, 1 + turn / 2); const uint64_t s = s_since; enter(SEARCH, r, !(turn & 1), false); s_since = s; ++turn;
}
static void words(uint64_t now)
{
    unsigned char b[256]; int from, code; for (int n; (n = vita_link_get(false, &from, &code, b, sizeof b)) >= 0;)
    {
        if (n < 1 || b[0] != VERSION) continue; if (code == W_HELLO && n >= (int)sizeof(Hello)) { const Hello &h = *(Hello *)b; int at = -1; for (int i = 0; i < 8; ++i) if (s_who[i].id == from) at = i; else if (at < 0 && (!s_who[i].id || now - s_who[i].heard > 8000000)) at = i; if (at >= 0) s_who[at] = { from, h.score, h.ready, h.maps, now }; }
        if (code == W_STATE && n >= (int)sizeof(State) && from == V.host && !master()) { const State &t = *(State *)b; if (t.map < NMAPS) { if (strcasecmp(Dvar_GetString("ui_mapname"), MAPS[t.map].map)) word("ui_mapname", MAPS[t.map].map); word("ui_gametype", "zom"); if (s_kind == SEARCH) s_map = t.map; } flag("party_timerVisible", t.counting); number("party_timer", t.timer); }
        if (code == W_GO && n >= (int)sizeof(Go) && from == V.host && !s_goAt) { s_go = *(Go *)b; s_go.room[47] = 0; if (s_go.map < NMAPS) s_goAt = now + 1, printf("VITA lobby: the host starts %s\n", MAPS[s_go.map].map); }
    }
}
// ---- into the match, and back: what the main menu has to know afterwards waits on the card ----
static const char *const FILE_ = "ux0:data/blackops/lobby.txt"; static bool inGame(void) { static const bool b = strstr(vita_args(), "+set vita_lobby 1") && !g_menuLevel; return b; }
static void keep(int kind, int map, bool host, int score, const char *room) { if (FILE *f = fopen(FILE_, "w")) { fprintf(f, "%d %d %d %d\n%s\n", kind, map, host, score, room); fclose(f); } }
static bool kept(int *kind, int *map, int *host, int *score, char *room) { FILE *f = fopen(FILE_, "r"); if (!f) return false; *room = 0; const bool ok = fscanf(f, "%d %d %d %d\n", kind, map, host, score) == 4 && fgets(room, 48, f); fclose(f); room[strcspn(room, "\r\n")] = 0; return ok && *kind && *map >= 0 && *map < NMAPS; }
static void begin(bool host) // the arguments of the match: as tools/net.sh gives them
{
    char a[200]; if (host) snprintf(a, sizeof a, "+set vita_lobby 1 +set vita_room %s +set vita_host %d +set bo1_expected_players %d ", s_go.room, s_go.players, s_go.players); else snprintf(a, sizeof a, "+set vita_lobby 1 +set vita_room %s +set vita_join 1 +set bo1_testclient 0 ", s_go.room);
    if (g_menuLevel) keep(s_kind, s_go.map, host, s_score, s_room); vita_restart_with(MAPS[s_go.map].map, a);
}
void vita_lobby_go(const char *map) // from the pause menu: RESTART LEVEL
{
    if (s_goAt || !vita_hosting()) return; char room[48] = "x"; if (const char *r = strstr(vita_args(), "+set vita_room ")) sscanf(r + 15, "%46[^ +\n]", room); const size_t l = strlen(room); if (room[l - 1] >= 'a' && room[l - 1] < 'z') ++room[l - 1]; else if (l < 46) strcat(room, "a"); // the old room may still have somebody in it
    s_go = Go{ VERSION, (unsigned char)mapOf(map), (unsigned char)vita_link_view().n, 0, {} }; snprintf(s_go.room, sizeof s_go.room, "%s", room); vita_link_send(0, W_GO, &s_go, sizeof s_go); s_goAt = vita_now_us() + 700000; printf("VITA lobby: everyone begins %s again\n", map);
}
void vita_lobby_end(void) { if (s_goAt) return; s_go = Go{ VERSION, 0, 0, 1, {} }; vita_link_send(0, W_GO, &s_go, sizeof s_go); s_goAt = vita_now_us() + 700000; printf("VITA lobby: the match ends, everyone back to the lobby\n"); }
void vita_join_word(int from, int code, const unsigned char *p, int n); // join.cpp
void vita_lobby_level(void)
{
    if (g_menuLevel || !vita_link_on()) return; const uint64_t now = vita_now_us(); V = vita_link_view(); static unsigned char b[3000]; int from, code; for (int n; (n = vita_link_get(false, &from, &code, b, sizeof b)) >= 0;) if (code == W_GO && n >= (int)sizeof(Go) && b[0] == VERSION && from == V.host && !s_goAt) s_go = *(Go *)b, s_go.room[47] = 0, s_goAt = now + 1; else vita_join_word(from, code, b, n);
    if (s_goAt && now >= s_goAt && !g_vitaOver) { if (s_go.end) vita_restart_with("frontend", ""); else begin(vita_hosting()); }
}
bool vita_lobby_back(char *to, int n, bool leaves) // main.cpp, as the program ends
{
    if (!inGame() || leaves) return false; int k, m, h, s; char r[48]; if (!kept(&k, &m, &h, &s, r)) return false; if (const gclient_s *c = g_entities[g_me].client) s = c->sess.cs.score.score; keep(k, m, h, s, r); snprintf(to, n, "+set vita_lobby 1 "); return true;
}
// ---- each step in the main menu ----
static void closeAll(UiContext &d, const char *open) { for (const char *m : { "menu_playercard", "menu_friends", "startmatch_popup", "leavelobbywarning", "leaveprivatelobbywarning", "settings", "popup_preferences_privacy", "popup_preferences_both", "findgame_category", "lobby_leaderboard", "menu_xboxlive_lobby", "menu_xboxlive_privatelobby" }) if (Menu_IsMenuOpenAndVisible(0, m)) Menus_CloseByName(0, &d, m); flag("invite_visible", true); flag("menu_xboxlive_buttons_visible", true); if (open) Menus_OpenByName(0, &d, open); }
static void ended(UiContext &d, const char *why) { leave(); closeAll(d, "menu_xboxlive"); if (why) vita_menu_notice(why); else Menus_OpenByName(0, &d, "menu_xboxlive_lobbyended"); }
static void comeBack(UiContext &d, const char *top) // after a match: through the pages to the lobby it began in
{
    static int kind, map, host, score, at; static char room[48]; static uint64_t next; const uint64_t now = vita_now_us(); if (at < 0) return; if (!at) { at = -1; if (!strstr(vita_args(), "+set vita_lobby 1") || !kept(&kind, &map, &host, &score, room)) return; remove(FILE_); s_score = score; if (!vita_link_start()) return; at = 1; printf("VITA lobby: back to %s\n", room); } if (now < next || level.time < 1500) return; next = now + 250000;
    if (at == 1) { if (!strcmp(top, "main_lockout")) { UI_KeyEvent(0, K_BUTTON_A, 1); UI_KeyEvent(0, K_BUTTON_A, 0); return; } if (strcmp(top, "main_text")) return; Menus_CloseByName(0, &d, "main_text"); Menus_OpenByName(0, &d, "main_online"); at = 2; }
    else if (at == 2) { flag("xblive_privatematch", kind == CUSTOM); flag("onlinegame", true); word("menu_parent_3d_tv_name", "main_online"); word("next_menu_name", kind == CUSTOM ? "menu_xboxlive_privatelobby" : "menu_xboxlive_lobby"); Menus_OpenByName(0, &d, "blackout_3d_tv"); s_map = map; if (kind == CUSTOM) enter(CUSTOM, room, host, false); else doSearch(); at = 3; }
    else if (at < 6) ++at; else { if (kind == CUSTOM) word("ui_mapname", MAPS[map].map); at = -1; } // the page itself sets the first map as it opens
}
// The PC's pages have their mouse: what one could only click gets a button here, and says which. The chat's field needs a keyboard: not shown.
static bool pages(UiContext &d, const char *top, unsigned hit) // true: the press is used up
{
    static bool done; if (!done) { done = true; static const struct { const char *was, *now; } T[] = { { "@PLATFORM_VIEW_PLAYER_CARD", "X: Join" } };
        // in the game's own table of texts, as the pages also measure their buttons by it
        static const struct { const char *name, *now; } L[] = { { "PLATFORM_PARTY_INVITE", "SQUARE: Friends" }, { "PLATFORM_PREFERENCES_BOTH", "TRIANGLE: Party Privacy" }, { "PLATFORM_PREFERENCES_PRIVACY", "TRIANGLE: Party Privacy" } }; for (auto &x : L) if (LocalizeEntry *e = DB_FindXAssetHeader(ASSET_TYPE_LOCALIZE_ENTRY, (char *)x.name, 0, 0).localize) e->value = x.now;
        for (int i = 0; i < d.menuCount; ++i) if (menuDef_t *m = d.Menus[i]; m && m->window.name && !strcasecmp(m->window.name, "menu_friends")) for (int k = 0; k < m->itemCount; ++k) if (textDef_s *t = Item_IsTextDefType(m->items[k]) ? Item_GetTextDef(m->items[k]) : nullptr; t && t->text) for (auto &x : T) if (!strcasecmp(t->text, x.was)) t->text = x.now; }
    // the two lists: the PC's want the mouse over them and a double click, here the pad begins in the list, goes up and down in it and cross takes the row
    static bool there; const bool friends = !strcmp(top, "menu_friends"), find = !strcmp(top, "findgame_category"); if (!(friends && s_list) && !find) there = false; else
    {
        menuDef_t *m = d.menuStack[d.openMenuCount - 1].menu; itemDef_s *l = Menu_FindFirstFocusableItemByName(0, &d, m, (char *)(friends ? "friends_list" : "playlist_list")); listBoxDef_s *b = l ? Item_GetListBoxDef(l) : nullptr; if (!b) return false; int &at = b->cursorPos[d.contextIndex]; const int n = friends ? s_list : (int)NMAPS;
        if (!there && Item_SetFocus(0, &d, l, l->window.rect.x + 1, l->window.rect.y + 1)) there = true, at = friends ? 0 : s_map, b->startPos[d.contextIndex] = 0, flag("category_selected", false), printf("VITA lobby: the list has the pad, %d rows\n", n); if (at < 0 || at >= n) at = 0;
        if (Window_HasFocus(d.contextIndex, &l->window))
        {
            const int way = (hit >> K_DPAD_DOWN & 1) - (hit >> K_DPAD_UP & 1); if (way && at + way >= 0 && at + way < n) { at += way; vita_lobby_select(friends ? 32 : 77, at); Item_RunEventScript(0, &d, l, "onListboxSelectionChange"); }
            if (hit >> K_BUTTON_A & 1) { if (friends) doJoin(at); else vita_lobby_select(77, at), Item_RunEventScript(0, &d, l, "doubleClick"); return true; } if (way) return true;
        }
    }
    if (strcmp(top, "menu_xboxlive") && strcmp(top, "menu_xboxlive_lobby") && strcmp(top, "menu_xboxlive_privatelobby")) return false; menuDef_t *m = d.menuStack[d.openMenuCount - 1].menu;
    for (int k = 0; k < m->itemCount; ++k) if (const textDef_s *t = Item_IsTextDefType(m->items[k]) ? Item_GetTextDef(m->items[k]) : nullptr; t && t->text && !strcasecmp(t->text, "@MENU_LOBBY_CHAT")) { for (int i = k - 2; i < m->itemCount; ++i) m->items[i]->window.dynamicFlags[0] &= ~4; break; }
    if (hit >> K_BUTTON_X & 1) { flag("ui_friendsListOpen", true); Menus_OpenByName(0, &d, "menu_friends"); return true; } if (hit >> K_BUTTON_Y & 1) { Menus_OpenByName(0, &d, strcmp(top, "menu_xboxlive") ? "popup_preferences_privacy" : "popup_preferences_both"); return true; } return false;
}
unsigned vita_lobby_step(UiContext &d, unsigned hit) // returns the keys to press
{
    const uint64_t now = vita_now_us(); if (vita_link_on()) V = vita_link_view(); else V = link_view{}; lookRound(); obey(); words(now); unsigned keys = hit; const menuDef_t *m = d.openMenuCount ? d.menuStack[d.openMenuCount - 1].menu : nullptr; const char *top = m && m->window.name ? m->window.name : ""; comeBack(d, top); if (pages(d, top, hit)) keys = 0;
    // "Connecting...": when the lobby answers, the choice is made once more by itself
    { static uint64_t since; if (strcmp(top, "popup_connectingtodw")) since = 0; else { if (!since) since = now; if (V.state == LINK_LOBBY || (V.state == LINK_FAILED && (V.refused || now - since > 12000000)) || now - since > 30000000) { for (const char *p : { "popup_connectingtodw", "popup_connectingtodwhandler" }) Menus_CloseByName(0, &d, p); if (V.state == LINK_LOBBY) keys = 1u << K_BUTTON_A; else vita_menu_notice(*V.error ? V.error : "Photon does not answer."); } } }
    if (s_kind == SEARCH && !s_goAt) search(now);
    // who is there; the host of a custom match cannot be replaced, as in the original its lobby closes with it
    static int host; static uint64_t gone; if (inRoom()) { gone = 0; if (!host) host = V.host, printf("VITA lobby: in %s, %d players, host %d, this is %d\n", V.room, V.n, V.host, V.me); if (s_kind == CUSTOM && host != V.host && !s_goAt) { printf("VITA lobby: the host has left\n"); host = 0; ended(d, nullptr); } } else { host = 0; if (!s_kind || s_goAt) gone = 0; else if (!gone) gone = now; else if (now - gone > (s_kind == SEARCH ? 30000000 : 60000000) && s_kind == CUSTOM) { gone = 0; char why[96]; snprintf(why, sizeof why, "%s", V.error); ended(d, *why ? why : nullptr); } else if (V.state == LINK_FAILED && V.refused) { static char why[96]; snprintf(why, sizeof why, "%s", V.error); gone = 0; ended(d, why); } }
    static uint64_t hello, state; if (inRoom() && now > hello) { hello = now + 1000000; const Hello h = { VERSION, s_ready, (unsigned char)haveMaps(), 0, s_score }; vita_link_send(0, W_HELLO, &h, sizeof h); }
    if (master() && !s_goAt)
    {
        static uint64_t end; static int seen; if (s_kind == SEARCH) { int yes = s_ready; for (int i = 0; i < V.n; ++i) if (V.who[i].id != V.me) for (auto &w : s_who) if (w.id == V.who[i].id) yes += w.ready; const int most = yes >= V.n ? 5 : V.n >= MOST ? 20 : 60; if (V.n < 2) end = 0; else if (!end || end > now + most * 1000000ull) end = now + most * 1000000ull; flag("party_timerVisible", end != 0); number("party_timer", end ? (int)((end - now + 999999) / 1000000) : 0); if (end && now >= end) end = 0, doGo(); } else end = 0, flag("party_timerVisible", false);
        if (now > state || seen != V.n) { state = now + 500000; seen = V.n; const State t = { VERSION, (unsigned char)(s_kind == SEARCH ? s_map : mapOf(Dvar_GetString("ui_mapname"))), (unsigned char)Dvar_GetInt("party_timer"), Dvar_GetBool("party_timerVisible") }; vita_link_send(0, W_STATE, &t, sizeof t); }
    }
    { int n[2] = { V.n, MOST }; char t[96]; snprintf(t, sizeof t, "%s", inRoom() ? UI_ReplaceConversionInts((char *)text("MENU_LOBBYPLAYERCOUNT"), 2, n) : ""); if (strcmp(Dvar_GetString("party_lobbyPlayerCount"), t)) word("party_lobbyPlayerCount", t); snprintf(t, sizeof t, "%s", UI_ReplaceConversionInt((char *)text("MENU_PARTYPLAYERCOUNT"), 1)); if (strcmp(Dvar_GetString("party_partyPlayerCount"), t)) word("party_partyPlayerCount", t); }
    if (s_goAt && now >= s_goAt && !g_vitaOver) begin(master()); return keys;
}
