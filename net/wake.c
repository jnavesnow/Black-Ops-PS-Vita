/* the Vita's network, once in a start of the program; only a game with others asks for it, so that its memory is not taken from the others */
#include <malloc.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#include <stdio.h>
char wake_said[128];
#define ROOM (192 << 10)
void net_wake(void) { static int up; if (up++) return; void* room = memalign(64, ROOM); const int m = sceSysmoduleLoadModule(SCE_SYSMODULE_NET); SceNetInitParam p = {room, ROOM, 0}; const int n = room ? sceNetInit(&p) : -1, c = sceNetCtlInit(); snprintf(wake_said, sizeof wake_said, "net: module %#x, start %#x, control %#x", (unsigned)m, (unsigned)n, (unsigned)c); }
