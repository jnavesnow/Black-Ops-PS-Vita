// vita/loading.cpp: the original's loading page of a multiplayer match (menu "connect": the map's picture, its name, the mode, a tip, a bar).
// A match is a program of its own, which has neither menus nor letters until most of it is read. So the menus before it draw the page, moving as in the original, and leave what they drew last in a file
// (ux0:data/blackops/loading.bin); the match shows that from its first moment. The bar goes by what is read of the files the match needs.
#include "bo1_web_prelude.h"
#include <psp2/io/stat.h>
#include <qcommon/cmd.h>
#include <universal/dvar.h>
#include <ui/ui_shared.h>
#include <ui/ui_utils.h>
#include "platform.h"
#include "hud.h"
#include "gfx.h"
void __cdecl UI_SetMap(char *mapname, const char *gametype); void __cdecl UI_DrawConnectScreen(int localClientNum); void __cdecl UI_DrawMapLevelshot(int localClientNum); void __cdecl UI_CloseAllMenus(int localClientNum); void vita_restart_with(const char *map, const char *args); extern bool g_front; bool vita_mp(void);
#include <gfx_d3d/r_material.h>
void Cbuf_ExecuteBuffer(int localClientNum, int controllerIndex, char *buffer);
float g_vitaBar[4]; // where the page has its bar (ui_atoms.cpp, UI_DrawLoadBar); the match draws it
volatile unsigned g_vitaRead; // bytes read so far (gfx.cpp, db_file_load.cpp)
static const char *const FILE_ = "ux0:data/blackops/loading.bin"; enum { MAGIC = 0x4C4F4131 }; struct Head { unsigned magic; char map[32], type[16]; float bar[4]; int lists; }; struct Part { int quads, runs; }; // Part, its runs, its corners: the page; for one who joins a second: "Awaiting host"
// ---- the menus' side ----
static char s_map[64], s_type[16], s_args[256]; static uint64_t s_since; static bool s_joins; static FILE *s_out; static int s_drawn; static bool s_over;
bool vita_loading_on(void) { return s_since; }
void vita_loading_go(const char *map, const char *type, const char *args)
{
    if (s_since) return; snprintf(s_map, sizeof s_map, "%s", map); snprintf(s_type, sizeof s_type, "%s", type); snprintf(s_args, sizeof s_args, "%s", args); s_joins = strstr(args, "+set vita_join 1"); UI_CloseAllMenus(0); char t[64]; snprintf(t, sizeof t, "loadscreen_%s", map); gfxFlatWant(gfxFlat(t)); sharedUiInfo.loadingScreen = Material_RegisterHandle(t, 36); UI_SetMap(s_map, s_type);
    Cbuf_ExecuteBuffer(0, 0, (char *)"selectStringTableEntryInDvar mp/didyouknow.csv 0 didyouknow"); s_drawn = 0; s_since = vita_now_us();
}
static void keep(const HudList &h) { const Part p = { h.quads, h.runs }; fwrite(&p, sizeof p, 1, s_out); fwrite(h.run, sizeof *h.run, h.runs, s_out); fwrite(h.v, sizeof *h.v, h.quads * 4, s_out); }
static void order(const char *t) { char b[128]; snprintf(b, sizeof b, "%s\n", t); Cbuf_ExecuteBuffer(0, 0, b); }
// The engine calls the page's words in (common.cpp: "meet"), then the names of map and mode drift past each other for 20 s. Kept are the two ends of that way (the match goes it by the clock), for one who joins both a second time with "Awaiting host".
void vita_loading_paint(void)
{
    if (s_drawn < 2) { UI_DrawConnectScreen(0); if (!s_drawn) s_drawn = 1, order("ui_animate connect * meet 500 1"); return; } const bool end = s_drawn % 2; if (s_drawn >= 4) Dvar_SetStringByName("ls_status", (char *)UI_SafeTranslateString("EXE_AWAITINGHOST"));
    order(end ? "ui_animate connect mapname end 0 1; ui_animate connect gametype end 0 1" : "ui_animate connect mapname slidein 0 1; ui_animate connect gametype slidein 0 1"); UI_DrawMapLevelshot(0);
}
// After the page was drawn into h.
void vita_loading_drawn(HudList &h)
{
    if (!s_since || s_over) return; static HudList *shown; if (s_drawn < 2) { if (vita_now_us() - s_since >= 1100000) { s_drawn = 2; shown = (HudList *)calloc(1, sizeof(HudList)); if (shown) *shown = h; s_out = fopen(FILE_, "wb"); Head d = {}; d.magic = MAGIC; snprintf(d.map, sizeof d.map, "%s", s_map); snprintf(d.type, sizeof d.type, "%s", s_type); memcpy(d.bar, g_vitaBar, sizeof d.bar); d.lists = s_joins ? 4 : 2; order("setlocalvarbool ls_showspinner 1"); if (s_out) fwrite(&d, sizeof d, 1, s_out); } return; }
    if (s_out) keep(h); if (shown) h = *shown; if (++s_drawn < (s_joins ? 6 : 4)) return; if (s_out) fclose(s_out); s_over = true; printf("VITA loading: the page for %s %s is kept, %d quads, the bar at %g %g, %g x %g\n", s_map, s_type, h.quads, g_vitaBar[0], g_vitaBar[1], g_vitaBar[2], g_vitaBar[3]); vita_restart_with(s_map, s_args);
}
// ---- the match's side ----
static HudList *s_list[4], *s_now; static Head s_head; static unsigned s_all; static bool s_waits; void vita_loading_waits(void) { s_waits = true; } // everything is read, the host has not answered yet
static unsigned sizeOf(const char *fmt, const char *m) { char d[96]; snprintf(d, sizeof d, fmt, m); SceIoStat st; return sceIoGetstat(d, &st) < 0 ? 0 : (unsigned)st.st_size; }
bool vita_loading_open(const char *map, const char *type)
{
    FILE *f = fopen(FILE_, "rb"); if (!f) return false; bool ok = fread(&s_head, sizeof s_head, 1, f) == 1 && s_head.magic == MAGIC && !strcasecmp(s_head.map, map) && !strcasecmp(s_head.type, type) && (s_head.lists == 2 || s_head.lists == 4);
    for (int i = 0; ok && i < s_head.lists; ++i) { Part p; ok = fread(&p, sizeof p, 1, f) == 1 && p.quads > 0 && p.quads < HUD_QUADS && p.runs > 0 && p.runs < HUD_RUNS; if (!ok) break; HudList *h = s_list[i] = (HudList *)calloc(1, sizeof(HudList)); ok = h && fread(h->run, sizeof *h->run, p.runs, f) == (size_t)p.runs && fread(h->v, sizeof *h->v, p.quads * 4, f) == (size_t)p.quads * 4; if (ok) h->quads = p.quads, h->runs = p.runs; }
    for (int i = 0; ok && i < s_head.lists; i += 2) ok = s_list[i]->quads == s_list[i + 1]->quads && s_list[i]->runs == s_list[i + 1]->runs && !memcmp(s_list[i]->run, s_list[i + 1]->run, s_list[i]->runs * sizeof(HudRun)); s_now = (HudList *)calloc(1, sizeof(HudList)); fclose(f); if (!ok || !s_now) { free(s_now); s_now = nullptr; for (HudList *&h : s_list) free(h), h = nullptr; return false; }
    for (const char *e : { "ux0:data/blackops/gfx/%s.pak", "ux0:data/blackops/gfx/%s.env", "ux0:data/blackops/gfx/%s.fx", "ux0:data/blackops/game/zone/Common/%s.ff", "ux0:data/blackops/game/zone/English/en_%s.ff" }) s_all += sizeOf(e, map); for (const char *z : { "code_post_gfx_mp", "common_mp", "patch_mp" }) s_all += sizeOf("ux0:data/blackops/game/zone/Common/%s.ff", z) + sizeOf("ux0:data/blackops/game/zone/English/en_%s.ff", z); return true;
}
// The spinner at the bar's end goes round once in 857 ms (cl_main.cpp, CL_DrawSpinnerPhysical): eight times one picture over the same middle.
static void turn(HudList &h)
{
    static const int mat = gfxFlat("spinner_wedge"); for (int i = 0; i < h.runs; ++i) { if (h.run[i].mat != mat || !h.run[i].count) continue; HudVert *v = h.v + h.run[i].first * 4; const int n = h.run[i].count * 4; float x = 0, y = 0; for (int k = 0; k < n; ++k) x += v[k].x / n, y += v[k].y / n; const float a = fmodf(vita_now_us() * 1e-6f / 0.85714288f, 1) * 2 * (float)M_PI, s = sinf(a), c = cosf(a); for (int k = 0; k < n; ++k) { const float p = v[k].x - x, q = v[k].y - y; v[k].x = x + p * c - q * s; v[k].y = y + p * s + q * c; } }
}
bool vita_loading_draw(void)
{
    if (!s_list[0]) return false; HudList *const *l = s_list + (s_waits && s_list[2] ? 2 : 0); gfxFlatStep(); const float way = fminf(1, vita_now_us() * 1e-6f / 20); *s_now = *l[0]; for (int i = 0; i < s_now->quads * 4; ++i) { const HudVert &a = l[0]->v[i], &b = l[1]->v[i]; s_now->v[i].x = a.x + (b.x - a.x) * way; s_now->v[i].y = a.y + (b.y - a.y) * way; } turn(*s_now); gfxFlatDraw(*s_now, nullptr, 1); static float part; const float now = s_all ? fminf(1, g_vitaRead / (float)s_all) : 0; if (now > part) part = now; const float *b = s_head.bar; if (b[2] > 0) gfxBox((int)b[0], (int)b[1], (int)(b[2] * part), (int)fmaxf(1, b[3]), 0xFFE6E6E6); return true;
}
void vita_loading_end(void) { if (!s_list[0]) return; printf("VITA loading: %u of %u KB read when the match shows\n", g_vitaRead >> 10, s_all >> 10); for (HudList *&h : s_list) free(h), h = nullptr; free(s_now); s_now = nullptr; }
