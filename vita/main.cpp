// The Vita program around the engine: clocks, memory, the log, the command line (ux0:data/blackops/args.txt), and the
// engine's main on a thread with a stack its large frames fit in.
#include "platform.h"
#include "test.h"
#include "menu.h"
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/power.h>
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <malloc.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string>
#include <vector>
#ifdef VITA_ALIGN
#define HEAP_MB 47 // the reporting build's program is 23 MB larger
#endif
#ifndef HEAP_MB
#define HEAP_MB 54   // Kino needs 31 MB besides the level memory, multiplayer 44; that is a block of its own (vita_pmem_open), as large as the mode needs. The rest of a Vita application's 365 MB (55 program, stacks) stays free for the picture
#endif
extern "C" { unsigned int _newlib_heap_size_user = HEAP_MB * 1024u * 1024u; unsigned int sceUserMainThreadStackSize = 256 * 1024; }
int bo1_vita_main(int argc, char **argv); bool g_vitaWatch; // the test player plays (checks); else the pad
extern "C" void vita_log_open(const char *log, const char *err); void vita_log_test(bool old); // log.cpp
#define ROOT "ux0:data/blackops/"
#define NEXT ROOT "next.txt" // the level the program starts anew with: a map the main menu chose, or the main menu after a game
#define TEST_ARGS "+set logfile 0 +set dedicated 1 +set bo1_zombies 1 +set bo1_headless 1 +set systemlink 1 +set net_port 28960 +set sv_maxclients 4 +set bo1_expected_players 1 " \
    "+set bo1_lobby_chars \"0 1 2 3\" +set bo1_testclient 1 +set bo1_testclient_fight 1 +set bo1_mod_svprof 1"

// The level memory: Kino needs 178 MB, the multiplayer maps less (the client's records are made for as many players as there can be, not for 18).
#ifndef PMEM_MB
#define PMEM_MB 186
#endif
#ifndef PMEM_MP_MB
#define PMEM_MP_MB 126 // the 14 maps need 109 to 116
#endif
#ifndef PMEM_SP_MB
#define PMEM_SP_MB 144 // a mission of the campaign: Cuba takes 133
#endif
static void *s_pmem; static unsigned s_pmemSize; extern "C" unsigned vita_pmem_size(void) { return s_pmemSize; } extern "C" void *vita_pmem_block(void) { return s_pmem; }
static bool vita_pmem_open(const char *text)
{
    s_pmemSize = (strstr(text, "vita_mission 1") ? PMEM_SP_MB : strstr(text, "bo1_zombies 1") ? PMEM_MB : PMEM_MP_MB) * 1024u * 1024u; SceKernelAllocMemBlockOpt o; memset(&o, 0, sizeof o); o.size = sizeof o; const SceUID b = sceKernelAllocMemBlock("level memory", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, s_pmemSize, nullptr);
    if (b < 0 || sceKernelGetMemBlockBase(b, &s_pmem) < 0) { printf("VITA no level memory: %08x\n", b); return false; } return true;
}
extern "C" uint64_t vita_now_us(void) { return sceKernelGetProcessTimeWide(); }
extern "C" void vita_wait_us(unsigned us) { sceKernelDelayThread(us); }
// The engine names its threads: the server (scripts, zombies, physics) gets a core to itself, the workers and the loader the third.
extern "C" void vita_tls_check(void);
static SceUID s_server; static struct { SceUID id; const char *name; } s_named[12]; static int s_nameds; // the engine's threads, for vita_log_standstill
extern "C" void vita_name_thread(const char *n)
{
    if (!strcmp(n, "Server")) s_server = sceKernelGetThreadId();
    { const int k = __atomic_fetch_add(&s_nameds, 1, __ATOMIC_RELAXED); if (k < 12) s_named[k] = { sceKernelGetThreadId(), n }; }
    const int m = !strcmp(n, "Server") ? SCE_KERNEL_CPU_MASK_USER_1 : !strncmp(n, "JQ Worker", 9) || !strcmp(n, "Database") || !strcmp(n, "Stream") || !strcmp(n, "occlusion") ? SCE_KERNEL_CPU_MASK_USER_2 : SCE_KERNEL_CPU_MASK_USER_0;
    const int r = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), m); printf("VITA thread \"%s\" (%x): core %d%s\n", n, sceKernelGetThreadId(), m >> 17, r < 0 ? " refused" : ""); if (!strcmp(n, "Server")) vita_tls_check();
}
extern "C" unsigned vita_memory_free(void) { struct mallinfo m = mallinfo(); return _newlib_heap_size_user - m.arena + m.fordblks; }
extern "C" void vita_memory_say(const char *when)
{
    struct mallinfo m = mallinfo(); SceKernelFreeMemorySizeInfo f; memset(&f, 0, sizeof f); f.size = sizeof f; sceKernelGetFreeMemorySize(&f);
    printf("VITA memory %s: heap used %u KB of %u, left to the system: main %d KB, video %d KB, joined %d KB\n", when, (unsigned)m.uordblks >> 10, _newlib_heap_size_user >> 10, f.size_user >> 10, f.size_cdram >> 10, f.size_phycont >> 10);
}
int vita_left(void) { SceKernelFreeMemorySizeInfo f; memset(&f, 0, sizeof f); f.size = sizeof f; sceKernelGetFreeMemorySize(&f); return f.size_user >> 10; } // KB of main memory

// addresses on the stack that point into the program; tools/where.py turns them into names
extern "C" void vita_anchor(void) {}
extern "C" void vita_log_stack(const char *msg)
{
    printf("VITA stop: %s\nVITA stack: anchor %08x", msg, (unsigned)&vita_anchor & ~1u);
    SceKernelModuleInfo mi; memset(&mi, 0, sizeof mi); mi.size = sizeof mi; unsigned lo = 0, hi = 0;
    if (sceKernelGetModuleInfo(sceKernelGetModuleIdByAddr((void *)&vita_anchor), &mi) >= 0) { lo = (unsigned)mi.segments[0].vaddr; hi = lo + mi.segments[0].memsz; }
    SceKernelThreadInfo ti; memset(&ti, 0, sizeof ti); ti.size = sizeof ti; unsigned *sp = (unsigned *)__builtin_frame_address(0), *end = sp + 1024;
    if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &ti) >= 0 && ti.stack) end = (unsigned *)((char *)ti.stack + ti.stackSize);
    for (int n = 0; sp < end && n < 60; ++sp) if ((*sp & 1) && *sp > lo && *sp < hi) { printf(" %08x", *sp & ~1u); ++n; }
    printf("\n"); fflush(stdout);
}

// The engine's thread stands still (seen from the picture's thread): what lies on its stack that points into the program, the outermost first; beyond the place where it waits there may be leftovers.
static void stackSay(const char *who, SceUID thread, unsigned lo, unsigned hi) { SceKernelThreadInfo ti; memset(&ti, 0, sizeof ti); ti.size = sizeof ti; if (thread <= 0 || sceKernelGetThreadInfo(thread, &ti) < 0 || !ti.stack) return; printf("VITA stop: %s: status %x, waits by %x for %x\nVITA stack: anchor %08x", who, ti.status, ti.waitType, ti.waitId, (unsigned)&vita_anchor & ~1u); const unsigned *a = (const unsigned *)ti.stack, *p = (const unsigned *)((const char *)ti.stack + ti.stackSize); int n = 0; while (p > a && n < 150) if (const unsigned w = *--p; (w & 1) && w > lo && w < hi) printf(" %08x", w & ~1u), ++n; printf("\n"); fflush(stdout); }
int vita_fx_thread(void); void vita_critical_say(void); // fx.cpp, win_common.cpp
void vita_log_standstill(int ms)
{
    SceKernelModuleInfo mi; memset(&mi, 0, sizeof mi); mi.size = sizeof mi; if (sceKernelGetModuleInfo(sceKernelGetModuleIdByAddr((void *)&vita_anchor), &mi) < 0 || !s_server) { printf("VITA stop: the engine stands still for %d ms\n", ms); return; }
    const unsigned lo = (unsigned)mi.segments[0].vaddr, hi = lo + mi.segments[0].memsz; printf("VITA stop: the engine stands still for %d ms\n", ms); fflush(stdout); { void vita_script_spots(); vita_script_spots(); fflush(stdout); } vita_critical_say(); fflush(stdout); for (int i = 0; i < s_nameds && i < 12; ++i) if (s_named[i].name && strcmp(s_named[i].name, "Database") && strcmp(s_named[i].name, "Stream")) stackSay(s_named[i].name, s_named[i].id, lo, hi); stackSay("the effects", vita_fx_thread(), lo, hi); fflush(stdout);
}
// The game is over, or the player ends it: back to the menu, as a new program with clean memory. The picture's thread does it when it is between two pictures.
volatile bool g_vitaOver; static char s_next[64], s_more[256]; static bool s_test, s_quit, s_alone; void vita_restart_map(const char *m) { snprintf(s_next, sizeof s_next, "%s", m); __sync_synchronize(); g_vitaOver = true; } void vita_restart_with(const char *m, const char *args) { snprintf(s_more, sizeof s_more, "%s", args); vita_restart_map(m); } void vita_restart_alone(void) { s_alone = true; vita_restart_map("frontend"); } void vita_quit(void) { s_quit = true; g_vitaOver = true; }
bool vita_lobby_back(char *to, int n, bool leaves); void vita_net_leave(void); void vita_save_wait(void); void vita_restart(void) { if (!*s_more && (!*s_next || !strcmp(s_next, "frontend")) && vita_lobby_back(s_more, sizeof s_more, s_alone)) s_test = false; vita_net_leave(); vita_save_wait(); vita_memory_say("at the end"); fflush(stdout); if (s_quit) sceKernelExitProcess(0); if (*s_next || !s_test) if (FILE *f = fopen(NEXT, "w")) fprintf(f, "%s\n%s\n", *s_next ? s_next : "frontend", s_more), fclose(f); const int e = sceAppMgrLoadExec("app0:eboot.bin", nullptr, nullptr); printf("VITA cannot start anew: %08x\n", e); fflush(stdout); sceKernelExitProcess(0); }
void vita_level_over(void) { printf("VITA the game is over\n"); g_vitaOver = true; for (;;) sceKernelDelayThread(1000000); }
static std::vector<std::string> g_args; static int run(SceSize, void *)
{
    std::vector<char *> v; for (auto &a : g_args) v.push_back((char *)a.c_str()); v.push_back(nullptr);
    const int r = bo1_vita_main((int)g_args.size(), v.data()); printf("VITA engine returned %d\n", r); fflush(stdout); sceKernelExitProcess(r); return r;
}

// Test 2 compared the packed lists of who is near (bo1_mod_sectorlist 1, bo1_mod_svab 427) with the game's own on a real Vita: 0.6 ms a step slower with 24 zombies, so they stay off. To compare again: args.txt and tools/ab.py.
static const char *s_text = ""; const char *vita_args(void) { return s_text; } void vita_read_pad(SceCtrlData *c);
// The multiplayer game: "mp" its main menu, "mp_..." a match (both without bo1_zombies); as in the original no system link, so that what one may carry is what one has earned.
#define MP_ARGS "+set logfile 0 +set dedicated 1 +set bo1_headless 1 +set systemlink 0 +set net_port 28960 +set demo_enabled 0 +set onlinegame 1 +set bo1_offline_menus 1 +set bo1_mod_svprof 1 +set sv_botsAllowMovement 1 +set sv_botsPressAttackBtn 1 +set sv_botsPressMeleeBtn 1"
// The campaign: one player, by the rules of the single-player program without Zombies.
#define SP_ARGS "+set logfile 0 +set dedicated 1 +set bo1_zombies 1 +set bo1_headless 1 +set systemlink 0 +set net_port 28960 +set sv_maxclients 1 +set bo1_expected_players 1 +set bo1_lobby_chars \"0\" +set bo1_testclient 1 +set bo1_testclient_god 0 +set bo1_mod_svprof 1 +set vita_mission 1"
static bool mission(const char *map) { static const char *const list[] = { "cuba", "vorkuta", "pentagon", "flashpoint", "khe_sanh", "hue_city", "kowloon", "fullahead", "creek_1", "river", "wmd_sr71", "wmd", "pow", "rebirth", "int_escape", "underwaterbase", "outro", "so_narrative1_frontend", "so_narrative2_frontend", "so_narrative3_frontend", "so_narrative4_frontend", "so_narrative5_frontend" }; for (const char *m : list) if (!strcmp(m, map)) return true; return false; }
static void level(char *to, int n, const char *map, const char *more) { if (!strcmp(map, "mp")) { snprintf(to, n, MP_ARGS " +set vita_front 1 %s", more); return; } if (!strncmp(map, "mp_", 3)) { snprintf(to, n, MP_ARGS " +set sv_maxclients 12 +set bo1_testclient 1 %s+map %s", more, map); return; } if (mission(map)) { snprintf(to, n, SP_ARGS " %s+map %s", more, map); return; } const bool menu = !strcmp(map, "frontend"); snprintf(to, n, "%s +set bo1_testclient_god %d %s+map %s", TEST_ARGS, menu, more, map); }
int main()
{
    scePowerSetArmClockFrequency(444); scePowerSetBusClockFrequency(222); scePowerSetGpuClockFrequency(222); scePowerSetGpuXbarClockFrequency(166);
    sceIoMkdir("ux0:data/blackops", 0777); sceIoMkdir(ROOT "home", 0777);
    // the logs of earlier runs stay on the card, as run-1.txt, run-1-err.txt and so on
    { SceIoStat st; char to[2][64]; if (sceIoGetstat(ROOT "log.txt", &st) >= 0 && st.st_size > 0) for (int i = 1; i < 100; ++i)
      { snprintf(to[0], 64, ROOT "run-%d.txt", i); snprintf(to[1], 64, ROOT "run-%d-err.txt", i); if (sceIoGetstat(to[0], &st) >= 0) continue; sceIoRename(ROOT "log.txt", to[0]); sceIoRename(ROOT "err.txt", to[1]); break; } }
    vita_log_open(ROOT "log.txt", ROOT "err.txt");
    vita_memory_say("at the start"); { const uint64_t a = vita_now_us(); for (int i = 0; i < 2000; ++i) vita_now_us(); printf("VITA clock: %u ns to look at it\n", (unsigned)((vita_now_us() - a) / 2)); }
    static char text[1536]; s_text = text; { char m[48] = "", more[300] = ""; if (FILE *f = fopen(NEXT, "r")) { if (fscanf(f, "%47[a-z0-9_]", m) != 1) *m = 0; if (fscanf(f, " %255[^\r\n]", more) != 1) *more = 0; fclose(f); sceIoRemove(NEXT); } if (!strcmp(m, "frontend")) strcat(more, " +set vita_back 1 "); else strcat(more, " "); if (*m) level(text, sizeof text, m, more); }
    if (!*text) if (FILE *f = fopen(ROOT "args.txt", "r")) { s_test = true; size_t n = fread(text, 1, sizeof text - 1, f); text[n] = 0; fclose(f); }
    for (char *c = text; *c; ++c) if (*c == '\n' || *c == '\r') *c = ' ';
    if (!strncmp(text, "logtest", 7)) { vita_log_test(strstr(text, "old")); sceKernelDelayThread(3000000); sceKernelExitProcess(0); }
    { SceCtrlData c; SceIoStat st; vita_read_pad(&c); if (!*text && !(c.buttons & SCE_CTRL_LTRIGGER) && sceIoGetstat(ROOT "game/zone/Common/frontend.ff", &st) >= 0 && sceIoGetstat(ROOT "gfx/frontend.pak", &st) >= 0) level(text, sizeof text, "frontend", ""); }
    if (!*text) // L held at the start, or no main menu on the card: the list of tests
    {
        static const char *map[] = { "+set bo1_testclient_god 0 +map zombie_theater", "+set bo1_testclient_god 1 +set vita_points 60000 +map zombie_theater", "+set bo1_testclient_god 1 +set mutator_quickStart 1 +set bo1_testclient_round 20 +map zombie_theater", "+set bo1_testclient_god 0 +map zombie_pentagon", "+set bo1_testclient_god 1 +set vita_points 60000 +map zombie_pentagon", "+set bo1_testclient_god 1 +set mutator_quickStart 1 +set bo1_testclient_round 20 +map zombie_pentagon" };
        snprintf(text, sizeof text, "%s %s", TEST_ARGS, map[vita_menu()]);
    }
    if (!vita_pmem_open(text)) return 1;
    g_vitaTest.pmemSize = vita_pmem_size(); vita_step("loading: the code is in, now the game's own files"); { static char map[48]; const char *m = strstr(text, "+map "); if (m && sscanf(m, "+map %47s", map) != 1) *map = 0; g_vitaWatch = strstr(text, "vita_watch"); g_front = strstr(text, "+set vita_front 1"); vita_screen_start(strstr(text, "vita_nopicture") ? "" : g_front ? "mp" : map); }
    g_args = {"bo1", "+set fs_b /ux0:/data/blackops/game +set fs_h /ux0:/data/blackops/home", text}; { bool vita_net_open(const char *); vita_net_open(text); } // the room of a game with others, while the level loads (join.cpp)
    const SceUID t = sceKernelCreateThread("engine", run, 0x10000100, 4 << 20, 0, SCE_KERNEL_CPU_MASK_USER_0, nullptr);
    if (t < 0) { printf("VITA no engine thread: %08x\n", t); return 1; }
    sceKernelStartThread(t, 0, nullptr); sceKernelWaitThreadEnd(t, nullptr, nullptr); return 0;
}
