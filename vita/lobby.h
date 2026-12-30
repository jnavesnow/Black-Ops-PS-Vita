// The lobby: the original's own pages for playing with others (menu_xboxlive: FIND MATCH, CUSTOM MATCH, the friends' list) with Photon's rooms behind them (link.h). The pages ask with their own orders
// (xstartpartyhost, xpartygo ...) and conditions (inlobby, gamehost ...); on the PC Steam answered those, here lobby.cpp does. When the match starts, each Vita begins the map as a new program and all meet again in a second room.
#pragma once
struct UiContext; struct Material;
void vita_lobby_begin(void);                                                    // before the pages are read
unsigned vita_lobby_step(UiContext &d, unsigned keys);                          // each step in the main menu; returns the keys that count
const char *vita_lobby_refuses(const char *menu, const char *item);             // why ONLINE cannot be chosen; nullptr: it can
bool vita_lobby_opens(const char *menu);                                        // a page that has another meaning here
int vita_lobby_count(int list);                                                 // rows of a list; -1: not one of the lobby's
const char *vita_lobby_cell(int list, int row, int column, bool lit, Material **picture); // nullptr: not one of the lobby's
bool vita_lobby_data(int list, int row, const char *field, char **text);
bool vita_lobby_select(int list, int row);
const char *vita_lobby_pick(int what);                                          // the chosen match: 0 picture, 1 the group's picture, 2 name, 3 what it is, 4 the group's name
void vita_lobby_go(const char *map);                                            // the host begins this map with everyone (also from a level: again)
void vita_lobby_level(void);                                                    // each step in a level with others: the host's word that it begins again or ends
void vita_lobby_end(void);                                                      // the host ends the match: everyone back to the lobby
bool vita_lobby_back(char *to, int n, bool leaves);                             // the arguments that bring the main menu back into the lobby; leaves: this player alone goes
