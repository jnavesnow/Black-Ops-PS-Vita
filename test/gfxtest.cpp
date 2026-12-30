// A small program of its own for the picture alone: a map's pack seen from given places (ux0:data/blackops/places.txt: x y z yaw pitch), or walked through freely.   test/gfx.sh
#include "../vita/gfx.h"
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
int _newlib_heap_size_user = 64 << 20; unsigned int sceUserMainThreadStackSize = 1 << 20;
#define D "ux0:data/blackops/"
static FILE *lg; static float P[64][6]; static int places;
static void axis(GfxView *v, float yaw, float pitch) { const float y = yaw * 0.017453293f, p = pitch * 0.017453293f, cy = cosf(y), sy = sinf(y), cp = cosf(p), sp = sinf(p); const float f[3] = { cp * cy, cp * sy, -sp }, l[3] = { -sy, cy, 0 }, u[3] = { sp * cy, sp * sy, cp }; memcpy(v->fwd, f, 12); memcpy(v->left, l, 12); memcpy(v->up, u, 12); }
// A few moving models at rest, to look at: name, place, yaw.
static struct { const char *name; float at[3], yaw; } SHOW[] = { { "c_ger_honorguard_body1", { -60, -1130, 80 }, 260 }, { "c_ger_zombie_head1", { -60, -1130, 80 }, 260 }, { "c_ger_honorguard_body2", { 20, -1090, 80 }, 280 }, { "c_ger_zombie_head2", { 20, -1090, 80 }, 280 }, { "c_zom_quad_body", { -130, -1100, 80 }, 270 }, { "c_zom_quad_head", { -130, -1100, 80 }, 270 }, { "zombie_wolf", { 80, -1160, 80 }, 250 }, { "t5_weapon_ak47_world", { -10, -1200, 140 }, 0 }, { "zombie_treasure_box", { 130, -1060, 80 }, 180 }, { "zombie_teddybear", { -20, -1150, 110 }, 270 } };
static GfxModel G[16]; static float B[16][160][3][4]; static int models(void) { int n = 0; for (auto &q : SHOW) { GfxModel &g = G[n]; memset(&g, 0, sizeof g); g.shape = gfxShape(q.name); g.owner = n; if (g.shape < 0) { fprintf(lg, "no %s\n", q.name); continue; } const float c = cosf(q.yaw * 0.0174533f), s = sinf(q.yaw * 0.0174533f); for (int b = 0; b < gfxBones(g.shape); ++b) { float (*m)[4] = B[n][b]; const float w[3][4] = { { c, -s, 0, q.at[0] }, { s, c, 0, q.at[1] }, { 0, 0, 1, q.at[2] } }; memcpy(m, w, 48); } for (int k = 0; k < 3; ++k) g.lo[k] = q.at[k] - (k == 2 ? 0 : 30), g.hi[k] = q.at[k] + (k == 2 ? 72 : 30); g.bones = B[n]; g.light[0] = q.at[0]; g.light[1] = q.at[1]; g.light[2] = q.at[2] + 32; ++n; } return n; }
int main(void) {
    scePowerSetArmClockFrequency(444); scePowerSetGpuClockFrequency(222); scePowerSetBusClockFrequency(222); scePowerSetGpuXbarClockFrequency(166); sceIoMkdir(D, 0777); lg = fopen(D "gfx.txt", "w"); setvbuf(lg, nullptr, _IOLBF, 512);
    if (FILE *f = fopen(D "places.txt", "r")) { while (places < 64 && fscanf(f, "%f %f %f %f %f %f", &P[places][0], &P[places][1], &P[places][2], &P[places][3], &P[places][4], &P[places][5]) == 6) ++places; fclose(f); } int w = 0, h = 0; if (FILE *f = fopen(D "size.txt", "r")) { if (fscanf(f, "%d %d", &w, &h) == 2) g_gfxSet.width = w, g_gfxSet.height = h; fclose(f); }
    if (!gfxOpen()) { fprintf(lg, "open: %s\n", g_gfxError); fclose(lg); sceKernelExitProcess(0); } const uint64_t t0 = sceKernelGetProcessTimeWide(); const bool ok = gfxLoad(D "gfx/zombie_theater.pak"); fprintf(lg, "load %s in %.2f s, video %.1f MB, main %.1f MB\n", ok ? "ok" : g_gfxError, (sceKernelGetProcessTimeWide() - t0) / 1e6, g_gfxStats.video / 1048576.0, g_gfxStats.memory / 1048576.0);
    const int shown = ok ? models() : 0; GfxView v = {}; const float fov = 65; v.tanY = tanf(fov * 0.5f * 0.017453293f) * 0.75f; v.tanX = v.tanY * 960 / 544; v.look = v.lookFrom = gfxLook("zombie_theater"); v.dt = 1 / 60.0f; float at[5] = { 0, -1300, 168, 90, 0 }; int place = -1, n = 0; unsigned old = 0; sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG); bool figures = true;
    if (!ok) for (int i = 0; i < 300; ++i) { gfxText(40, 40, ~0u, "%s", g_gfxError); gfxFrame(nullptr, nullptr, 0); }
    for (; ok;) {
        SceCtrlData c; sceCtrlPeekBufferPositive(0, &c, 1); const unsigned hit = c.buttons & ~old; old = c.buttons;
        if (places) { if (n % 40 == 0) { if (place >= 0) { fprintf(lg, "place %d: cell %d, %d cells, %d groups, %d models, %d draws, %d triangles, cpu %.2f (rooms %.2f) gpu %.2f frame %.1f ms, exposure %.2f\n", place, g_gfxStats.cell, g_gfxStats.cells, g_gfxStats.groups, g_gfxStats.models, g_gfxStats.draws, g_gfxStats.tris, g_gfxStats.cpu, g_gfxStats.walk, g_gfxStats.gpu, g_gfxStats.frame, g_gfxStats.exposure); fprintf(lg, "shot %d\n", place); char p[64]; snprintf(p, sizeof p, D "ok-%d", place); SceIoStat st; for (int k = 0; k < 400 && sceIoGetstat(p, &st) < 0; ++k) gfxFrame(&v, nullptr, 0, G, shown); } if (++place == places) break; memcpy(at, P[place], 20); } }
        else { const float s = c.buttons & SCE_CTRL_LTRIGGER ? 12 : 4; auto a = [](int q) { q -= 128; return abs(q) < 24 ? 0 : q / 128.0f; }; at[3] -= a(c.rx) * 2.5f; at[4] += a(c.ry) * 2; for (int k = 0; k < 3; ++k) at[k] += (-a(c.ly) * v.fwd[k] - a(c.lx) * v.left[k]) * s; if (hit & SCE_CTRL_SELECT) figures = !figures; if (hit & SCE_CTRL_TRIANGLE) g_gfxSet.look = !g_gfxSet.look; if (hit & SCE_CTRL_START) break; }
        ++n; memcpy(v.eye, at, 12); axis(&v, at[3], at[4]); if (figures && !places) { gfxBox(10, 10, 420, 72, 0x80000000); gfxText(16, 14, ~0u, "cpu %.1f  gpu %.1f  frame %.1f ms", g_gfxStats.cpu, g_gfxStats.gpu, g_gfxStats.frame); gfxText(16, 36, ~0u, "%d draws %d tris %d models", g_gfxStats.draws, g_gfxStats.tris, g_gfxStats.models); gfxText(16, 58, ~0u, "%.0f %.0f %.0f cell %d of %d", at[0], at[1], at[2], g_gfxStats.cell, g_gfxStats.cells); }
        gfxFrame(&v, nullptr, 0, G, shown);
    }
    fprintf(lg, "done\n"); fclose(lg); gfxFinish(); sceKernelExitProcess(0); return 0;
}
