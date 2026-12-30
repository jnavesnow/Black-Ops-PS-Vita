// Vitas together over Photon (net/photon.c): a thread of its own owns the connection. The engine's packets (web/web_net.cpp) and the words of the lobby each have a queue.
// A player's address in the engine is 10.66.0.<number in the Photon room>:28960.
#pragma once
enum { LINK_OFF, LINK_WAY, LINK_LOBBY, LINK_ROOM, LINK_FAILED };
struct link_view { int state, me, host, n, open; struct { int id; char name[32]; } who[8]; char error[96], room[48]; bool refused; int rtt; /* ms to Photon and back */ };
struct link_room { char name[48]; int players, max; };
bool vita_link_can(void); // is there an App ID on the card
bool vita_link_start(void); // false: no App ID on the card; error says so
void vita_link_room(const char *room, int max, bool make, bool hidden); // stays in it, goes back to it when the connection was lost; "": back to the lobby
void vita_link_close(void); // nobody else comes into the room
link_view vita_link_view(void);
int vita_link_rooms(char (*name)[48], int *players, int max); // the rooms one can see
int vita_link_all(link_room *to, int max); // the same with the full ones
void vita_link_flush(int ms); // waits until what was sent is out, at most so long
bool vita_link_send(int to, int code, const void *data, int n); // to 0: all the others; false: too much waits, the packet is dropped as on any network
int vita_link_get(bool packets, int *from, int *code, void *data, int max); // -1: nothing there
bool vita_link_on(void); const char *vita_link_name(void); enum { LINK_PACKET = 1 }; // code 1 is the engine's
