// Playing in another Vita's game (join.cpp). The host's program is the original's server with everything in it; the Vita that joins has the same map loaded, but its engine never runs the level: each step it takes the
// original's snapshot from the host and puts it where the picture, the display and the sounds look anyway (g_entities, level, sv.configstrings), so all of those stay as they are.
#pragma once
extern int g_me;                                                          // which of the players sits at this Vita; the host: 0
bool vita_joined(void);                                                   // this Vita plays in another's game
bool vita_join_ready(void);                                               // something has come from the host
void vita_join_step(void);                                                // instead of the level's own step (sv_main_mp.cpp)
int vita_join_list(int *to, int max);                                     // the numbers of the things there are
const char *vita_join_state(void);                                        // for the loading picture: what it waits for; nullptr: nothing
struct msg_t; void vita_join_gamestate(msg_t *msg);                       // cl_parse_mp.cpp
bool vita_client_memory(void);                                            // hud.cpp: the client's own records
void vita_join_say(const char *answer); void vita_net_bye(void); const char *vita_join_why(int n);
bool vita_net_open(const char *args); bool vita_hosting(void); int vita_net_players(void); void vita_host_step(void); void vita_net_leave(void); // the room of this game: begun with the program (main.cpp)
