// see link.h
#include "link.h"
#include "platform.h"
#include <pthread.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
extern "C" {
#include "../net/photon.h"
void net_wake(void); extern char wake_said[128];
}
#define VERSION "blackops-vita-2" // only the same version meets
static pthread_mutex_t M = PTHREAD_MUTEX_INITIALIZER; struct lock { lock() { pthread_mutex_lock(&M); } ~lock() { pthread_mutex_unlock(&M); } };
// a ring of messages of any length: { length, player, code } and the bytes, in fours
struct ring
{
    unsigned char *d; int size, r, w; struct head { unsigned short n; unsigned char who, code; };
    void begin(int n) { d = (unsigned char *)malloc(n); size = d ? n : 0; r = w = 0; } int used() const { return (w - r + size) % size; }
    void out(const void *p, int n) { const int a = n < size - w ? n : size - w; memcpy(d + w, p, a); memcpy(d, (const char *)p + a, n - a); w = (w + n) % size; }
    void in(void *p, int n) { const int a = n < size - r ? n : size - r; if (p) memcpy(p, d + r, a), memcpy((char *)p + a, d, n - a); r = (r + n) % size; }
    bool put(int who, int code, const void *p, int n) { const int m = (n + 3) & ~3; if (!size || used() + m + 4 >= size - 4) return false; const head h = {(unsigned short)n, (unsigned char)who, (unsigned char)code}; out(&h, 4); static const char none[4] = {}; out(p, n); out(none, m - n); return true; }
    int get(int *who, int *code, void *p, int max) { if (!size || r == w) return -1; head h; in(&h, 4); const int m = (h.n + 3) & ~3, k = h.n > max ? -1 : h.n; if (k < 0) in(nullptr, m); else { in(p, h.n); in(nullptr, m - h.n); } *who = h.who; if (code) *code = h.code; return k < 0 ? 0 : k; }
};
static ring s_packets, s_words, s_out; static link_view V; static char s_id[64], s_name[32], s_region[16], s_server[64], s_room[48]; static int s_max; static bool s_make, s_hidden, s_changed, s_closing, s_up; static unsigned s_lost, s_dropped; static ph_room s_list[PH_ROOMS]; static int s_nlist;
static double secs(void) { return vita_now_us() * 1e-6; }
static void say(const char *f, ...) { char t[256]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); printf("VITA net: %s\n", t); }
static unsigned s_count[4]; /* sent, bytes of it, received, bytes */ static void got(int from, int code, const uint8_t *p, int n) { lock l; ++s_count[2]; s_count[3] += n; if (!(code == LINK_PACKET ? s_packets : s_words).put(from, code, p, n)) ++s_lost; }
static bool file(const char *path, char *o, int n) { FILE *f = fopen(path, "r"); if (!f) return false; char fmt[16]; snprintf(fmt, sizeof fmt, " %%%ds", n - 1); const bool ok = fscanf(f, fmt, o) == 1; fclose(f); if (!ok) *o = 0; return ok; }
static void look(void) // what the others may know of it
{
    lock l; V.state = ph.state == PH_ROOM ? LINK_ROOM : ph.state == PH_LOBBY ? LINK_LOBBY : ph.state == PH_FAILED ? LINK_FAILED : LINK_WAY; V.me = ph.state == PH_ROOM ? ph.me : 0; V.host = V.n = 0; V.refused = ph.refused; V.rtt = ph.rtt;
    if (ph.state == PH_ROOM) { V.host = ph_host_id(); for (int i = 0; i < ph.nplayers && i < 8; ++i) { V.who[i].id = ph.players[i].id; snprintf(V.who[i].name, 32, "%s", ph.players[i].name); } V.n = ph.nplayers; }
    if (ph.error[0] || ph.state == PH_ROOM || ph.state == PH_LOBBY) snprintf(V.error, sizeof V.error, "%s", ph.error); snprintf(V.room, sizeof V.room, "%s", ph.state == PH_ROOM ? ph.room : ""); s_nlist = ph.nrooms; memcpy(s_list, ph.rooms, sizeof s_list);
}
static int work(SceSize, void *)
{
    net_wake(); say("%s", wake_said); ph.got = got; ph.log = say; ph_start(s_id, VERSION, s_name, s_region, s_server[0] ? s_server : nullptr); double again = 0, told = 0; static unsigned char b[PH_MAX + 8]; bool left = false;
    for (;;)
    {
        const double now = secs(); ph_update(); bool changed, make, hidden, closing; int max; char room[48]; { lock l; changed = s_changed; s_changed = false; make = s_make; hidden = s_hidden; max = s_max; memcpy(room, s_room, sizeof room); closing = s_closing; }
        if (changed && (ph.state == PH_ROOM || ph.state == PH_ENTERING) && strcmp(ph.room, room)) { ph_leave(); again = 0; }
        if (changed) again = 0;
        if (ph.state == PH_FAILED && !ph.refused) { if (!again) again = now + 2; else if (now > again) { again = 0; char was[96]; snprintf(was, sizeof was, "%s", ph.error); ph_start(s_id, VERSION, s_name, s_region, s_server[0] ? s_server : nullptr); snprintf(ph.error, sizeof ph.error, "%s", was); } }
        else if (ph.state == PH_LOBBY && *room && now > again) { again = now + 1.2; if (make) ph_host(room, max, hidden); else ph_join(room); } // the others may be there before the host is
        if (ph.state == PH_ROOM) { again = 0; if (closing) { lock l; s_closing = false; } if (closing) ph_close_room(); }
        for (int i = 0; i < 64 && ph_waiting() < 24000; ++i) { int to, code, n; { lock l; n = s_out.get(&to, &code, b, PH_MAX); } if (n < 0) break; ph_send_to(to, code, b, n); ++s_count[0]; s_count[1] += n; } ph_update(); look();
        if (now - told > 15) { const double t = now - told; told = now; if (ph.state == PH_ROOM && s_count[0] + s_count[2] > 60) printf("VITA net: a second %.0f messages out, %.1f KB, %.0f in, %.1f KB; %d players\n", s_count[0] / t, s_count[1] / t / 1024, s_count[2] / t, s_count[3] / t / 1024, ph.nplayers); memset(s_count, 0, sizeof s_count); lock l; if (s_lost || s_dropped) printf("VITA net: %u packets lost on the way in, %u not sent\n", s_lost, s_dropped); s_lost = s_dropped = 0; }
        sceKernelDelayThread(4000);
    }
    (void)left; return 0;
}
const char *vita_link_name(void) { if (!*s_name) { SceAppUtilInitParam i; SceAppUtilBootParam b; memset(&i, 0, sizeof i); memset(&b, 0, sizeof b); sceAppUtilInit(&i, &b); char t[SCE_SYSTEM_PARAM_USERNAME_MAXSIZE] = ""; if (!file("ux0:data/blackops/name.txt", s_name, sizeof s_name)) { sceAppUtilSystemParamGetString(SCE_SYSTEM_PARAM_ID_USERNAME, (SceChar8 *)t, sizeof t); int k = 0; for (const char *c = t; *c && k < 31; ++c) if (*c >= 32 && *c < 127 && !strchr("\\\";%^", *c)) s_name[k++] = *c; s_name[k] = 0; } if (!*s_name) snprintf(s_name, sizeof s_name, "Player"); } return s_name; }
static bool appId(void) { static const char *const at[] = {"ux0:data/blackops/appid.txt", "ux0:data/reflex/appid.txt", "ux0:data/GRMP00001/appid.txt"}; for (const char *p : at) if (*s_id || file(p, s_id, sizeof s_id)) return true; return false; }
bool vita_link_can(void) { return appId(); }
bool vita_link_start(void)
{
    if (s_up) return true; vita_link_name();
    if (!appId()) { snprintf(V.error, sizeof V.error, "No Photon App ID: ux0:data/blackops/appid.txt"); V.state = LINK_FAILED; V.refused = true; say("%s", V.error); return false; }
    file("ux0:data/blackops/region.txt", s_region, sizeof s_region); file("ux0:data/blackops/server.txt", s_server, sizeof s_server); s_packets.begin(192 << 10); s_words.begin(48 << 10); /* a match's host gets the statistics of whoever joins */ s_out.begin(96 << 10); if (!s_packets.d || !s_words.d || !s_out.d) { say("no memory"); return false; }
    // before every other worker of the third core: it only ever takes a moment, and behind them it would stand still
    const SceUID t = sceKernelCreateThread("net", work, 100, 0x10000, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (t < 0) { say("no thread: %#x", t); return false; } V.state = LINK_WAY; s_up = true; sceKernelStartThread(t, 0, nullptr); return true;
}
bool vita_link_on(void) { return s_up; }
void vita_link_room(const char *room, int max, bool make, bool hidden) { lock l; snprintf(s_room, sizeof s_room, "%s", room); s_max = max; s_make = make; s_hidden = hidden; s_changed = true; s_closing = false; }
void vita_link_close(void) { lock l; s_closing = true; }
link_view vita_link_view(void) { lock l; return V; }
int vita_link_rooms(char (*name)[48], int *players, int max) { lock l; int n = 0; for (int i = 0; i < s_nlist && n < max; ++i) if (s_list[i].open && s_list[i].players < s_list[i].max) { memcpy(name[n], s_list[i].name, 48); players[n++] = s_list[i].players; } return n; }
int vita_link_all(link_room *to, int max) { lock l; int n = 0; for (int i = 0; i < s_nlist && n < max; ++i) if (s_list[i].open) { memcpy(to[n].name, s_list[i].name, 48); to[n].players = s_list[i].players; to[n++].max = s_list[i].max; } return n; }
void vita_link_flush(int ms) { for (int i = 0; i < ms / 10; ++i) { { lock l; if (V.state != LINK_ROOM || (s_out.r == s_out.w && ph_waiting() <= 0)) return; } sceKernelDelayThread(10000); } }
bool vita_link_send(int to, int code, const void *p, int n) { lock l; if (V.state != LINK_ROOM || n > PH_MAX) return false; if (s_out.put(to, code, p, n)) return true; ++s_dropped; return false; }
int vita_link_get(bool packets, int *from, int *code, void *p, int max) { lock l; return (packets ? s_packets : s_words).get(from, code, p, max); }
