// The screen of the test: figures on the left, the map from above on the right. Its own thread on the third core.
#include "test.h"
#include "platform.h"
#include "font.h"
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/stat.h>
#include <malloc.h>
#include <math.h>
#include <stdarg.h>
#include <string.h>
VitaTest g_vitaTest; extern "C" { char g_vitaTitle[64] = "Black Ops engine test"; volatile unsigned g_vitaPadTime; }
static unsigned *s_fb[2], *s_px; static int s_back; char g_vitaStep[96] = "starting";
#define s_step g_vitaStep
 static volatile int s_stop;
static const int W = 960, H = 544, RX = 420, RW = 540;
static void box(int x, int y, int w, int h, unsigned c) { for (int j = y < 0 ? 0 : y; j < y + h && j < H; ++j) for (int i = x < 0 ? 0 : x; i < x + w && i < W; ++i) s_px[j * W + i] = c; }
static void text(int x, int y, unsigned c, const char *fmt, ...)
{
    char b[160]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    for (const char *p = b; *p; ++p, x += FONT_W)
    {
        if (*p < 32 || *p > 126 || x + FONT_W > W || y + FONT_H > H) continue;
        const unsigned char *g = g_font[*p - 32];
        for (int j = 0; j < FONT_H; ++j) for (int i = 0; i < FONT_W; ++i) if (const unsigned v = g[j * FONT_W + i])
            s_px[(y + j) * W + x + i] = 0xFF000000 | (((c >> 16 & 255) * v / 255) << 16) | (((c >> 8 & 255) * v / 255) << 8) | ((c & 255) * v / 255);
    }
}
// For checks in the emulator, which has no buttons here: a file ux0:data/blackops/fake.txt with a menu number presses X in the menu, then walks, turns and shoots; pictures go to shot-*.raw.
int g_vitaFake = -1;
#define s_fake g_vitaFake
 static unsigned s_frames;
void vita_read_pad(SceCtrlData *c)
{
    static bool asked; if (!asked) { asked = true; if (FILE *f = fopen("ux0:data/blackops/fake.txt", "r")) { if (fscanf(f, "%d", &s_fake) != 1) s_fake = 0; fclose(f); } }
    sceCtrlPeekBufferPositive(0, c, 1);
    static struct { float from, to; int v[4]; unsigned b; } plan[128]; static int plans = -1; if (plans < 0) { plans = 0; if (FILE *f = fopen("ux0:data/blackops/fakepad.txt", "r")) { auto *q = plan; while (plans < 128 && fscanf(f, "%f %f %d %d %d %d %x", &q->from, &q->to, q->v, q->v + 1, q->v + 2, q->v + 3, &q->b) == 7) ++q, ++plans; fclose(f); } } // checks of the picture in the emulator: seconds of the game, sticks, buttons
    if (plans > 0) { extern volatile int g_opening; static float rest; static uint64_t last; { bool vita_paused(void); const uint64_t n = vita_now_us(); if (g_vitaTest.running && vita_paused()) rest += (n - last) * 1e-6f; last = n; } /* the engine rests, the plan goes on */ const float t = g_vitaTest.levelTime > 0 && !g_opening ? rest + g_vitaTest.levelTime / 1000.0f : vita_now_us() * 1e-6f - 1000; /* before the level runs: the program's seconds less 1000 */ c->buttons = 0; c->lx = c->ly = c->rx = c->ry = 128; /* no real pad in between */ for (int i = 0; i < plans; ++i) if (t >= plan[i].from && t < plan[i].to) { c->lx = plan[i].v[0]; c->ly = plan[i].v[1]; c->rx = plan[i].v[2]; c->ry = plan[i].v[3]; c->buttons |= plan[i].b; } { extern volatile int g_followStick; if (g_followStick >= 0) c->lx = g_followStick; } return; }
    if (s_fake < 0) return;
    if (!g_vitaTest.running) { c->buttons = s_frames == 30 + 10 * s_fake ? SCE_CTRL_CROSS : s_frames >= 30 && s_frames < 30 + 10 * s_fake && s_frames % 10 == 0 ? SCE_CTRL_DOWN : 0; return; }
    const int t = g_vitaTest.levelTime; if (t > 12000 && t < 30000) { c->ly = 0; c->rx = t % 4000 < 1500 ? 200 : 128; c->buttons = t % 500 < 250 ? SCE_CTRL_RTRIGGER : 0; }
}
static void shot(const char *name) { if (s_fake < 0) return; char p[64]; snprintf(p, sizeof p, "ux0:data/blackops/shot-%s.raw", name); if (FILE *f = fopen(p, "wb")) { fwrite(s_px, 4, W * H, f); fclose(f); } }
static void flip() { ++s_frames; SceDisplayFrameBuf f = { sizeof f, s_px, (unsigned)W, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, (unsigned)W, (unsigned)H }; sceDisplaySetFrameBuf(&f, SCE_DISPLAY_SETBUF_NEXTFRAME); sceDisplayWaitVblankStart(); s_back ^= 1; s_px = s_fb[s_back]; }
static SceUID s_block; static void open_screen()
{
    if (s_fb[0]) return;
    SceUID b = s_block = sceKernelAllocMemBlock("test screen", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 4 << 20 | 256 << 10, nullptr); void *p = nullptr; sceKernelGetMemBlockBase(b, &p);
    s_fb[0] = (unsigned *)p; s_fb[1] = s_fb[0] + (W * H + 65535 & ~65535); s_px = s_fb[0]; sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
}
static const unsigned WHITE = 0xFFFFFF, GREY = 0x909090, ORANGE = 0x30A0FF, GREEN = 0x60E060, RED = 0x4040FF;
extern volatile bool g_vitaOver; void vita_restart(void);
extern "C" int vita_menu(void)
{
    open_screen();
    static const char *name[] = { "Kino der Toten", "Kino der Toten with 60000 points, you cannot die", "Kino der Toten from round 20 (24 zombies), you cannot die", "Five", "Five with 60000 points, you cannot die", "Five from round 20 (24 zombies), you cannot die" }, *file[] = { "zombie_theater", "zombie_theater", "zombie_theater", "zombie_pentagon", "zombie_pentagon", "zombie_pentagon" };
    int at = 0; unsigned old = ~0u; bool have[6]; for (int i = 0; i < 6; ++i) { char p[128]; snprintf(p, sizeof p, "ux0:data/blackops/game/zone/Common/%s.ff", file[i]); SceIoStat st; have[i] = sceIoGetstat(p, &st) >= 0; }
    for (;;)
    {
        SceCtrlData c; vita_read_pad(&c); const unsigned hit = c.buttons & ~old; old = c.buttons;
        if (hit & SCE_CTRL_DOWN) at = (at + 1) % 6; if (hit & SCE_CTRL_UP) at = (at + 5) % 6;
        if (hit & SCE_CTRL_CROSS && have[at]) { snprintf(g_vitaTitle, sizeof g_vitaTitle, "%s", name[at]); return at; }
        if (hit & SCE_CTRL_START) sceKernelExitProcess(0);
        box(0, 0, W, H, 0xFF181818); text(40, 40, ORANGE, "Black Ops engine on the Vita: test 10, the list of tests");
        text(40, 80, GREY, "Without L held at the start: the game's own main menu."); text(40, 104, GREY, "In the game: START menu, SELECT settings (held: scoreboard). All controls: README.txt");
        for (int i = 0; i < 6; ++i) text(80, 170 + 34 * i, i == at ? WHITE : GREY, "%s %s%s", i == at ? ">" : " ", name[i], have[i] ? "" : "   (files not on the memory card)");
        text(40, 400, GREY, "Up/down: choose    X: start    START: leave"); if (s_frames == 25) shot("menu"); flip();
    }
}
extern "C" void vita_step(const char *what) { if (strncmp(s_step, what, sizeof s_step - 1)) printf("VITA loading, %.1f s: %s\n", vita_now_us() / 1e6, what); snprintf(s_step, sizeof s_step, "%s", what); }
extern "C" void vita_memory_say(const char *when); bool vita_show_open(const char *map); void vita_show_start(void); extern "C" unsigned int _newlib_heap_size_user;
static int loop(SceSize, void *)
{
    static const char *part[12] = { "other", "things", "zombie minds", "path finding", "animation", "collision", "scripts", "script calls", "network", "player", "spacing", "zombie moves" };
    unsigned old = ~0u;
    for (;;)
    {
        SceCtrlData c; vita_read_pad(&c); if (c.buttons & ~old & SCE_CTRL_START || g_vitaOver) vita_restart(); old = c.buttons;
        const VitaTest &t = g_vitaTest; static int seen = -1; static unsigned heap; // asking malloc walks all it holds: once per report
        if (t.windows != seen) { seen = t.windows; heap = (unsigned)mallinfo().uordblks; if (seen == 1 || seen % 6 == 0) vita_memory_say("while playing"); }
        box(0, 0, W, H, 0xFF181818);
        text(16, 10, ORANGE, "%s", g_vitaTitle);
        if (!t.running)
        {
            text(16, 50, WHITE, "%s", s_step); text(16, 80, GREY, "%d seconds", (int)(vita_now_us() / 1000000)); text(16, 520, GREY, "START: end");
        }
        else
        {
            text(16, 36, WHITE, "%d:%02d   round %d", t.levelTime / 60000, t.levelTime / 1000 % 60, t.round); text(16, 58, WHITE, "%d zombies, %d killed, %d points", t.alive, t.killed, t.score);
            text(16, 92, ORANGE, "One engine step, in ms (50 allowed)"); text(16, 114, t.mean < 25 ? GREEN : t.mean < 50 ? ORANGE : RED, "average %.1f   usual %.1f", t.mean, t.p50); text(16, 136, WHITE, "slowest 1%% %.1f   worst %.1f", t.p99, t.worst); text(16, 158, GREY, "whole run: average %.1f   worst %.1f", t.windows ? t.sumMean / t.windows : 0.0, t.worstEver);
            for (int i = 0, y = 192; i < 12; ++i, y += 20) { text(16, y, GREY, "%-13s%6.2f", part[i], t.part[i]); box(240, y + 5, (int)(t.part[i] * 12) > 160 ? 160 : (int)(t.part[i] * 12), 11, 0xFF30A0FF); }
            text(16, 446, ORANGE, "Memory"); text(16, 468, WHITE, "level %u of %u MB", (t.pmemLow + t.pmemSize - t.pmemHigh) >> 20, t.pmemSize >> 20); text(16, 490, WHITE, "heap %u of %u MB", heap >> 20, _newlib_heap_size_user >> 20);
            text(16, 518, GREY, "Sticks: move   R: shoot   START: end");
            box(RX, 0, RW, H, 0xFF101010); const float scale = RW / 3200.0f, cx = RX + RW / 2, cy = H / 2;
            for (int i = 0; i < t.nodes; ++i) if (const float *o = t.node(i)) { const int x = (int)(cx + (o[0] - t.player[0]) * scale), y = (int)(cy - (o[1] - t.player[1]) * scale); if (x > RX && x < W - 3 && y > 0 && y < H - 3) box(x, y, 3, 3, fabsf(o[2] - t.player[2]) < 100 ? 0xFF707070 : 0xFF303030); }
            for (int i = 0; i < t.dots; ++i) { const VitaDot d = t.dot[i]; const int x = (int)(cx + (d.x - t.player[0]) * scale), y = (int)(cy - (d.y - t.player[1]) * scale); if (x > RX + 5 && x < W - 5 && y > 5 && y < H - 5) box(x - 4, y - 4, 8, 8, d.what == 1 ? 0xFF4040FF : 0xFF404080); }
            const float a = t.yaw * 0.01745329f; for (int i = 4; i < 26; ++i) box((int)(cx + cosf(a) * i) - 1, (int)(cy - sinf(a) * i) - 1, 3, 3, 0xFFFFFFFF); box((int)cx - 5, (int)cy - 5, 10, 10, 0xFF60E060);
        }
        if (!t.running && s_frames % 20 == 0) shot("loading"); if (t.windows >= 2 && s_frames % 40 == 0) shot("play"); flip(); fflush(stdout); // the log to the card
        sceKernelDelayThread(t.running ? 90000 : 300000); // less while loading: the loader shares this core
    }
}
void vita_screen_close(void) { if (!s_fb[0]) return; sceKernelFreeMemBlock(s_block); s_fb[0] = nullptr; }
// with a picture of the map: show.cpp; without: the map from above
extern "C" void vita_screen_start(const char *map)
{
    if (*map) { open_screen(); box(0, 0, W, H, 0xFF181818); text(40, 40, ORANGE, "%s", g_vitaTitle); text(40, 76, WHITE, "loading: the picture's pack"); flip(); if (vita_show_open(map)) return; }
    open_screen(); SceUID t = sceKernelCreateThread("test screen", loop, 0x10000100 + 20, 64 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (t >= 0) sceKernelStartThread(t, 0, nullptr);
}
