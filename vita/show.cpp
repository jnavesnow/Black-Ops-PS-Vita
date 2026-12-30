// The picture of the running game, on a thread of its own (first core): between the last two engine steps, with the player's look turned at the picture's own speed. Also the pad and the settings.
#include "scene.h"
#include "aim.h"
#include "video.h"
#include "film.h"
#include "cgame.h"
#include "gfx.h"
#include "test.h"
#include "platform.h"
#include "sound.h"
#include "mixer.h"
#include "menu.h"
#include "fx.h"
#include "fxdraw.h"
bool __cdecl Com_IsSPCampaignLevel(const char *mapName); // common.h
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/stat.h>
#include <arm_neon.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
bool vita_mp(void);
void vita_read_pad(SceCtrlData *c); void vita_screen_close(void); extern "C" void vita_memory_say(const char *when); extern int g_vitaFake; extern bool g_vitaWatch; extern volatile bool g_vitaOver; const char *vita_args(void); void vita_restart(void); extern float g_sceneMs[4]; extern char g_vitaStep[96];
static const uint32_t WHITE = 0xFFFFFFFF, GREY = 0xFFA0A0A0, ORANGE = 0xFF30A0FF, DARK = 0xB0000000; static const float RAD = 0.01745329f;
// ---- settings: every cut of the picture can be switched, and is kept on the card ----
static int s_size = 0, s_models = 0, s_figures = 0, s_watch = 0, s_gunOn = 1; static const int SIZE[][2] = { { 960, 544 }, { 800, 454 }, { 704, 400 }, { 640, 364 } }; static const float RANGE[] = { 1, 0.75f, 0.5f, 0.35f };
struct Item { const char *name; int *i; bool *b; int n; const char *const *say; }; static const char *const S_SIZE[] = { "960 x 544", "800 x 454", "704 x 400", "640 x 364" }, *const S_CROWD[] = { "bodies behind simpler", "in full detail", "simpler, fastest" }, *const S_RANGE[] = { "as on the PC", "3/4", "1/2", "1/3" };
static const char *const S_PLACE[] = { "speakers", "headphones" }, *const S_LEVEL[] = { "quiet", "loud" };
int g_padInvert, g_padSense = 1, g_padSticks, g_padButtons; volatile bool g_padSave; const float SENSE[SENSES] = { 0.6f, 1, 1.4f, 1.8f, 2, 2.2f, 2.6f, 3, 3.5f, 4 }; static const char *const S_SENSE[] = { "1 (low)", "2 (medium)", "3", "4 (high)", "5", "6", "7 (very high)", "8", "9", "10 (insane)" }, *const S_STICKS[] = { "default", "southpaw", "legacy", "legacy southpaw" }, *const S_BUTTONS[] = { "default", "tactical", "lefty", "nomad", "charlie" };
static bool s_allItems; bool vita_all_items(void) { return s_allItems; } // off: rank and COD Points decide, as in the original
static const Item ITEM[] = { { "Picture size", &s_size, 0, 4, S_SIZE }, { "Distance of fine models", &s_models, 0, 4, S_RANGE }, { "Small things (placed models)", 0, &g_gfxSet.models }, { "Dirt and paint layers on walls", 0, &g_gfxSet.layers }, { "Lights that change", 0, &g_gfxSet.changing }, { "Fog", 0, &g_gfxSet.fog }, { "Film look (colours)", 0, &g_gfxSet.look }, { "Glow of bright places", 0, &g_gfxSet.glow }, { "Wait for the screen (no tearing)", 0, &g_gfxSet.vsync }, { "Figures at the top", &s_figures, 0, 2, 0 }, { "Look inversion (up and down)", &g_padInvert, 0, 2, 0 }, { "Watch the test player", &s_watch, 0, 2, 0 }, { "Hands and gun", &s_gunOn, 0, 2, 0 }, { "A whole crowd close by", &g_gfxSet.crowd, 0, 3, S_CROWD }, { "On-screen display", 0, &g_hudOn }, { "Sound", 0, &g_soundOn }, { "Echo of the rooms", 0, &g_mixEchoOn }, { "Sound heard with", &g_soundPlace, 0, 2, S_PLACE }, { "Listening level", &g_soundLevel, 0, 2, S_LEVEL }, { "Reflections on the gun", 0, &g_gfxSet.shine }, { "Main menu: room in full light", 0, &g_gfxSet.room }, { "Main menu: smooth edges", 0, &g_gfxSet.smooth }, { "Effects (flashes, blood, smoke)", 0, &g_gfxSet.effects }, { "The faintest smoke too", 0, &g_gfxSet.faint }, { "Look sensitivity", &g_padSense, 0, SENSES, S_SENSE }, { "Stick layout", &g_padSticks, 0, 4, S_STICKS }, { "Button layout", &g_padButtons, 0, 5, S_BUTTONS }, { "Target assist (slower on an enemy)", 0, &g_aimOn }, { "Everything unlocked (multiplayer)", 0, &s_allItems }, { "Loose objects (bottles, chairs, boxes)", 0, &g_gfxSet.loose }, { "Bullet holes and blood on walls", 0, &g_gfxSet.marks }, { "Shadows of figures", 0, &g_gfxSet.shades }, { "Light from shots, blasts and machines", 0, &g_gfxSet.flashes }, { "Heat shimmer", 0, &g_gfxSet.shimmer }, { "Smoke fades out before walls", 0, &g_gfxSet.softSmoke } };
enum { ITEMS = sizeof ITEM / sizeof *ITEM }; static int s_first[ITEMS]; static bool s_menu; static int s_at; static const char *SAVE = "ux0:data/blackops/picture.txt";
static void apply(void) { g_gfxSet.width = SIZE[s_size][0]; g_gfxSet.height = SIZE[s_size][1]; g_gfxSet.modelRange = RANGE[s_models]; }
static void settings(bool write) { FILE *f = fopen(SAVE, write ? "w" : "r"); if (f) { for (const Item &i : ITEM) { int v = i.i ? *i.i : *i.b; if (write) fprintf(f, "%d ", v); else if (fscanf(f, "%d", &v) == 1 && v >= 0 && v < (i.i ? i.n : 2)) { if (i.i) *i.i = v; else *i.b = v; } } fclose(f); } apply(); }
static void menu(unsigned hit)
{
    const int rows = ITEMS + !g_menuLevel; // the main menu has its own way out
    if (hit & SCE_CTRL_CIRCLE) { s_menu = false; return; }
    if (hit & SCE_CTRL_DOWN) s_at = (s_at + 1) % rows; if (hit & SCE_CTRL_UP) s_at = (s_at + rows - 1) % rows; const int d = hit & (SCE_CTRL_RIGHT | SCE_CTRL_CROSS) ? 1 : hit & SCE_CTRL_LEFT ? -1 : 0;
    if (d && s_at < ITEMS) { const Item &i = ITEM[s_at]; if (i.i) *i.i = (*i.i + d + i.n) % i.n; else *i.b = !*i.b; settings(true); const int v = i.i ? *i.i : *i.b; printf("VITA setting: %s: %s\n", i.name, i.say ? i.say[v] : v ? "on" : "off"); } if (s_at == ITEMS && hit & SCE_CTRL_CROSS) { gfxFinish(); vita_restart(); }
    const int H = 15, top = 4; gfxBox(160, top, 680, 58 + H * rows + 14, 0xD8000000); gfxText(190, top + 14, ORANGE, "Settings"); for (int k = 0; k < ITEMS; ++k) { const Item &i = ITEM[k]; const int v = i.i ? *i.i : *i.b; gfxText(190, top + 46 + H * k, k == s_at ? WHITE : GREY, "%s %-34s %s", k == s_at ? ">" : " ", i.name, i.say ? i.say[v] : v ? "on" : "off"); } if (rows > ITEMS) gfxText(190, top + 52 + H * ITEMS, s_at == ITEMS ? WHITE : GREY, "%s End the game", s_at == ITEMS ? ">" : " ");
}
// ---- the pad ----
static volatile float s_stick[4]; static volatile unsigned s_buttons, s_tap; static float s_ads, s_rate[2];
unsigned vita_taps(void) { return __atomic_exchange_n(&s_tap, 0, __ATOMIC_RELAXED); } // pressed since the last step, however short
unsigned vita_taps_seen(void) { return s_tap; }
extern "C" void vita_sticks(float *lx, float *ly, float *rx, float *ry, unsigned *b) { *lx = s_stick[0]; *ly = s_stick[1]; *rx = s_stick[2]; *ry = s_stick[3]; *b = s_buttons; }
// the look as the console game turns it: AimAssist_ApplyTurnRates with its own numbers and aim_assist/view_input_3.graph; aim.cpp slows it near an enemy and follows them
static void look(float x, float y, float side, const Scene &s, float dt)
{
    static const float G[][2] = { { 0, 0 }, { 0.1242f, 0.0423f }, { 0.2238f, 0.0885f }, { 0.3210f, 0.1553f }, { 0.4118f, 0.2419f }, { 0.5116f, 0.3508f }, { 1, 1 } }; const float d = fminf(1, sqrtf(x * x + y * y)); int i = 1; while (i < 6 && d > G[i][0]) ++i; const float g = G[i - 1][1] + (G[i][1] - G[i - 1][1]) * (d - G[i - 1][0]) / (G[i][0] - G[i - 1][0]);
    float slow[2], yaw = g_view.yaw, pitch = g_view.pitch; if (vita_aim_look(x, y, side, s.eye, s.fov, s_ads, dt, slow, &pitch, &yaw)) x = y = 0, slow[0] = slow[1] = 1; extern volatile float g_lookSense; const float sense = g_lookSense > 0 ? (float)g_lookSense : SENSE[g_padSense], zoom = tanf(s.fov * 0.00872665f) * 0.75f / 0.47780272f * sense; float ax = fabsf(x * g), ay = fabsf(y * g); if (ay <= ax) ay *= 1 - (ax - ay); else ax *= 1 - (ay - ax); // aim_scale_view_axis: a push mostly to the side goes to the side
    const float want[2] = { ax * (260 + (90 - 260) * s_ads) * zoom * slow[0], ay * (90 + (55 - 90) * s_ads) * zoom * slow[1] }; for (int k = 0; k < 2; ++k) s_rate[k] = want[k] <= s_rate[k] ? want[k] : fminf(want[k], s_rate[k] + 1200 * sense * dt);
    yaw = yaw - (x < 0 ? -1 : 1) * s_rate[0] * dt; pitch = pitch + (y < 0 ? -1 : 1) * (g_padInvert ? -1 : 1) * s_rate[1] * dt; if (yaw > 180) yaw -= 360; if (yaw < -180) yaw += 360; g_view.yaw = yaw; g_view.pitch = fmaxf(-85, fminf(85, pitch));
}
// The original's layouts (buttons_*.cfg, thumbstick_*.cfg in code_pre_gfx), given as what the default layout's button does.
static unsigned layout(unsigned b, float *v)
{
    enum : unsigned { AIM = 0x100, FIRE = 0x200, STANCE = 0x2000, FRAG = 0x10, FRAG2 = 1u << 29, KNIFE = 1u << 30 }; static unsigned was; static bool aim; auto swap = [&b](unsigned p, unsigned q) { const unsigned n = (b & p ? q : 0) | (b & q ? p : 0); b = (b & ~(p | q)) | n; };
    if (g_padSticks == 1 || g_padSticks == 3) { float t = v[1]; v[1] = v[3]; v[3] = t; } if (g_padSticks == 1 || g_padSticks == 2) { float t = v[0]; v[0] = v[2]; v[2] = t; } // southpaw: walk right, look left; legacy: turn left, step right
    if (g_padButtons == 1 || g_padButtons == 3) swap(STANCE, KNIFE); if (g_padButtons == 2) swap(AIM, FIRE); if (g_padButtons == 4) { const bool l = b & AIM, u = b & (FRAG | FRAG2); b &= ~(AIM | FRAG | FRAG2); if (l) b |= FRAG; if (u) b |= AIM; }
    if (g_padButtons >= 3) { if (b & ~was & AIM) aim = !aim; if (b & 0x1040) aim = false; /* sprint, another gun */ was = b; b = (b & ~AIM) | (aim ? AIM : 0); } else aim = false; return b;
}
static void pad(float dt, const Scene *s)
{
    if (g_padSave) g_padSave = false, settings(true);
    if (s && s->watch && !s_menu && !g_menuOver) { static bool x; SceCtrlData q; vita_read_pad(&q); if (q.buttons & SCE_CTRL_CROSS && !x) g_watchFar = !g_watchFar; x = q.buttons & SCE_CTRL_CROSS; }
    static unsigned old = ~0u; SceCtrlData c; vita_read_pad(&c); const unsigned hit = c.buttons & ~old; old = c.buttons; const bool wasList = s_menu; if (hit & SCE_CTRL_START) { if (s_menu) s_menu = false; else if (!g_menuLevel) g_pauseAsk = true; } static uint64_t selectAt; static bool scores; if (hit & SCE_CTRL_SELECT) selectAt = vita_now_us(); if (!(c.buttons & SCE_CTRL_SELECT)) { if (selectAt && !scores) s_menu = !s_menu; selectAt = 0; scores = false; } else if (selectAt && vita_now_us() - selectAt > 250000) scores = true; /* a tap: the port's settings; held: the scoreboard */ if (g_settingsOpen) g_settingsOpen = false, s_menu = true; if (g_settingsReset) { g_settingsReset = false; for (int k = 0; k < ITEMS; ++k) if (ITEM[k].i) *ITEM[k].i = s_first[k]; else *ITEM[k].b = s_first[k]; settings(true); } g_hudScores = scores && !s_menu && !g_menuOver /* a page of the game is up, alone in Zombies its clock stands still */; if (wasList != s_menu) printf("VITA settings: %s at %d s\n", s_menu ? "open" : "closed", g_vitaTest.levelTime / 1000);
    auto f = [](int v) { const float x = (v - 128) / 127.0f, a = fabsf(x); return a < 0.2f ? 0.0f : (x < 0 ? -1 : 1) * fminf(1, (a - 0.2f) / 0.75f); }; float v[4] = { f(c.lx), f(c.ly), f(c.rx), f(c.ry) }; unsigned b = c.buttons & ~(SCE_CTRL_START | SCE_CTRL_SELECT); static bool held; if (s_menu) held = true; else if (!c.buttons) held = false; /* what closed the list is not a press for the game */ if (g_menuOpen) { const bool mine = held && !g_menuOver; vita_menu_pad(mine || s_menu ? 0 : c.buttons & ~SCE_CTRL_SELECT, mine || s_menu ? 0 : v[0], mine || s_menu ? 0 : v[1]); }
    SceTouchData t; memset(&t, 0, sizeof t); sceTouchPeek(SCE_TOUCH_PORT_FRONT, &t, 1); if (g_menuOpen && !s_menu && (g_front || g_menuOver)) vita_menu_touch(t.reportNum > 0, t.report[0].x / 2, t.report[0].y / 2); for (unsigned i = 0; i < t.reportNum && i < 6; ++i) b |= (t.report[i].x > 960) != (g_padButtons == 2) ? 1u << 30 : t.report[i].y < 544 ? 1u << 28 : 1u << 29; // right half of the screen: knife; left half: grenade, its upper part: special grenade
    if (s_menu) { menu(hit); memset(v, 0, sizeof v); } g_settingsShown = s_menu; if (g_menuOver) held = true, memset(v, 0, sizeof v); /* the game's pause menu has the pad */ if (held) b = 0; b = layout(b, v); for (int k = 0; k < 4; ++k) s_stick[k] = v[k]; if (s_watch) { memset(v, 0, sizeof v); b = 0; g_view.own = false; } s_buttons = b; __atomic_fetch_or(&s_tap, b, __ATOMIC_RELAXED);
    if (!s) return; if (!s_watch) { if (g_menuLevel || s->tied || (s->watch && !s->above)) g_view.own = false; else if (!g_view.own) { g_view.yaw = s->angles[1]; g_view.pitch = s->angles[0] - 360 * floorf(s->angles[0] / 360 + 0.5f); /* a scene can end at 350: that is -10 */ g_view.own = true; } g_vitaPadTime = (unsigned)(vita_now_us() / 1000) | 1; }
    s_ads = s->ads; if (g_view.own) look(v[2], v[3], v[0], *s, dt);
}
// ---- between two steps ----
static void axes(const float *q, float m[3][4]) { const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], s = n > 0 ? 2 / n : 0, x = q[0] * s, y = q[1] * s, z = q[2] * s, xx = q[0] * x, yy = q[1] * y, zz = q[2] * z, xy = q[0] * y, xz = q[0] * z, yz = q[1] * z, wx = q[3] * x, wy = q[3] * y, wz = q[3] * z; m[0][0] = 1 - yy - zz; m[0][1] = xy - wz; m[0][2] = xz + wy; m[1][0] = xy + wz; m[1][1] = 1 - xx - zz; m[1][2] = yz - wx; m[2][0] = xz - wy; m[2][1] = yz + wx; m[2][2] = 1 - xx - yy; }
void __cdecl AnglesToQuat(const float *angles, float *quat); // com_math
static void mixQ(const float *a, const float *b, float f, float *o) { const float g = 1 - f, h = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -f : f; for (int k = 0; k < 4; ++k) o[k] = a[k] * g + b[k] * h; }
static void mix3(const float *a, const float *b, float f, float *o) { for (int k = 0; k < 3; ++k) o[k] = a[k] + (b[k] - a[k]) * f; }
static bool near3(const float *a, const float *b) { float d = 0; for (int k = 0; k < 3; ++k) d += (a[k] - b[k]) * (a[k] - b[k]); return d < 128 * 128; }
static inline void times(const float a[3][4], const float b[3][4], float o[3][4])
{
    const float32x4_t b0 = vld1q_f32(b[0]), b1 = vld1q_f32(b[1]), b2 = vld1q_f32(b[2]), last = vreinterpretq_f32_u32(vsetq_lane_u32(~0u, vdupq_n_u32(0), 3));
    for (int r = 0; r < 3; ++r) { const float32x4_t x = vld1q_f32(a[r]); float32x4_t y = vmulq_lane_f32(b0, vget_low_f32(x), 0); y = vmlaq_lane_f32(y, b1, vget_low_f32(x), 1); y = vmlaq_lane_f32(y, b2, vget_high_f32(x), 0); vst1q_f32(o[r], vaddq_f32(y, vreinterpretq_f32_u32(vandq_u32(vreinterpretq_u32_f32(x), vreinterpretq_u32_f32(last))))); }
}
// A model's bones for the picture: blended between two steps (was: the step before, or null), placed by e, times each bone's way back from its rest place (or null)
static void pose(const SceneBone *was, const SceneBone *from, float f, const float (*rest)[3][4], const float e[3][4], int n, float (*out)[3][4])
{
    for (int b = 0; b < n; ++b)
    {
        float32x4_t q = vld1q_f32(from[b].q), t = vld1q_f32(from[b].t); if (was) { const float32x4_t p = vld1q_f32(was[b].q), u = vld1q_f32(was[b].t), d = vmulq_f32(p, q); const float32x2_t h = vadd_f32(vget_low_f32(d), vget_high_f32(d)); const float g = vget_lane_f32(vpadd_f32(h, h), 0) < 0 ? -f : f; q = vmlaq_n_f32(vmulq_n_f32(p, 1 - f), q, g); t = vmlaq_n_f32(u, vsubq_f32(t, u), f); }
        float x[4], z[4], l[3][4], r[3][4]; vst1q_f32(x, q); vst1q_f32(z, t); axes(x, l); for (int a = 0; a < 3; ++a) l[a][3] = z[a]; if (rest) times(l, rest[b], r), times(e, r, out[b]); else times(e, l, out[b]);
    }
}
static void back(const float *b, float o[3][4]) { float m[3][4]; axes(b, m); for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) o[r][c] = m[c][r]; o[r][3] = -(m[0][r] * b[4] + m[1][r] * b[5] + m[2][r] * b[6]); } }
static float (*s_rest)[3][4]; static const float (*restOf(int shape))[3][4] // each bone's way back from its rest place, worked out once a shape
{
    static int *at; static int used; enum { REST = 9000, SHAPES = 1024 }; if (!at) { at = (int *)malloc(SHAPES * sizeof *at); for (int i = 0; i < SHAPES; ++i) at[i] = -1; s_rest = (float(*)[3][4])malloc(REST * sizeof *s_rest); } if (shape >= SHAPES || !s_rest) return nullptr; if (at[shape] >= 0) return s_rest + at[shape];
    const int n = gfxBones(shape); const float (*b)[8] = gfxBase(shape); if (used + n > REST) return nullptr; for (int i = 0; i < n; ++i) { float (*o)[4] = s_rest[used + i]; if (!b) { memset(o, 0, 48); o[0][0] = o[1][1] = o[2][2] = 1; gfxScale(shape, o); continue; } back(b[i], o); gfxScale(shape, o); }
    at[shape] = used; used += n; return s_rest + at[shape];
}
static const float (*gunRest(int shape, const char *name, const float (*base)[8], int n))[3][4] // the last few guns' and hands'
{
    static struct { char name[48]; float (*r)[3][4]; unsigned used; } k[6]; static unsigned now; int old = 0; for (int i = 0; i < 6; ++i) { if (k[i].r && !strcmp(k[i].name, name)) { k[i].used = ++now; return k[i].r; } if (k[i].used < k[old].used) old = i; }
    free(k[old].r); k[old].r = (float(*)[3][4])malloc(n * sizeof *k[old].r); if (!k[old].r) return nullptr; snprintf(k[old].name, sizeof k[old].name, "%s", name); k[old].used = ++now; for (int i = 0; i < n; ++i) back(base[i], k[old].r[i]), gfxScale(shape, k[old].r[i]); return k[old].r;
}
static char s_name[64]; // the map
// The video on the screens of the main menu's wall: which one the level's scripts want.
static void films(void)
{
    static unsigned was; const unsigned now = g_filmTurn; if (was != now) { was = now; __sync_synchronize(); if (*g_filmName) { char p[96]; snprintf(p, sizeof p, "ux0:data/blackops/video/%s.mp4", g_filmName); videoPlay(p, g_filmCircle, false); } else videoStop(); } gfxFilm(videoPicture());
}
static const float (*vecOf(int ent))[4] { for (int i = 0, n = g_vecs; i < n; ++i) if (g_vec[i].ent == ent) return g_vec[i].v; return nullptr; }
static GfxModel s_model[256], s_gunModel[4]; static GfxBrush s_brush[SCENE_BRUSHES]; static float (*s_bone)[3][4]; static float s_dog; static float s_build;
// "vita_room 10 30": what stands where after 10 and 30 seconds, for the baker (bake/room.cpp), and how far the eye moves.
static void roomSay(const GfxView &v, int nm, int nb, const char *when)
{
    static float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; static uint64_t from, said; static int at[2], n = -1; const uint64_t t = vita_now_us(); if (!from) from = said = t, n = sscanf(when, "%d %d", at, at + 1); for (int k = 0; k < 3; ++k) lo[k] = fminf(lo[k], v.eye[k]), hi[k] = fmaxf(hi[k], v.eye[k]);
    if (t - said > 2000000) { said = t; printf("VITA eye %d s: %.3f %.3f %.3f to %.3f %.3f %.3f, look %.3f %.3f %.3f, tan %.4f\n", (int)((t - from) / 1000000), lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], v.fwd[0], v.fwd[1], v.fwd[2], v.tanX); for (int k = 0; k < 3; ++k) lo[k] = 1e9f, hi[k] = -1e9f; }
    static int done; if (done >= n || (t - from) / 1000000 < (unsigned)at[done]) return; char p[64]; snprintf(p, sizeof p, "ux0:data/blackops/room-%d.txt", done++); FILE *f = fopen(p, "w"); if (!f) return; fprintf(f, "eye %f %f %f fwd %f %f %f\n", v.eye[0], v.eye[1], v.eye[2], v.fwd[0], v.fwd[1], v.fwd[2]);
    for (int i = 0; i < nb; ++i) { const GfxBrush &g = s_brush[i]; fprintf(f, "wall %d at %g %g %g\n", g.model, g.m[0][3], g.m[1][3], g.m[2][3]); }
    for (int i = 0; i < nm; ++i) { const GfxModel &g = s_model[i]; const int b = g.still ? 1 : gfxBones(g.shape); fprintf(f, "model %s owner %d film %d still %d ready %d bones %d hide %x %x %x %x %x light %g %g %g\n", gfxShapeName(g.shape), g.owner, g.film, g.still, g.ready, b, g.hide[0], g.hide[1], g.hide[2], g.hide[3], g.hide[4], g.light[0], g.light[1], g.light[2]); for (int k = 0; k < b; ++k) { for (int r = 0; r < 3; ++r) for (int c = 0; c < 4; ++c) fprintf(f, "%.7g ", g.bones[k][r][c]); fputc('\n', f); } }
    fclose(f); printf("VITA room written: %s, %d models\n", p, nm);
}
static void frame(float dt)
{
    vita_fx_hold();
    const unsigned n = g_scenes; __sync_synchronize(); const Scene &c = g_scene[(n - 1) % SCENES], &p = n > 1 && !c.cut ? g_scene[(n - 2) % SCENES] : c; const uint64_t now = vita_now_us(); const float f = n > 1 ? fmaxf(0, fminf(1, (now - c.at) / (c.span * 1000))) : 1; pad(dt, &c); enum { BONES = 3072 };
    { void vita_log_standstill(int ms); static unsigned told; if (now > c.at + 8000000 && told != n) told = n, vita_log_standstill((int)((now - c.at) / 1000)); }
    extern bool com_spCampaign; filmStep(g_menuOver); if (!g_menuLevel && com_spCampaign) gfxFilm(g_levelFilm);
    if (!s_bone) s_bone = (float(*)[3][4])malloc(BONES * sizeof *s_bone);
    GfxView v; memset(&v, 0, sizeof v); float a[3]; if (c.flips == p.flips && near3(c.eye, p.eye)) mix3(p.eye, c.eye, f, v.eye); else memcpy(v.eye, c.eye, 12); for (int k = 0; k < 3; ++k) { float d = c.angles[k] - p.angles[k]; if (d > 180) d -= 360; if (d < -180) d += 360; a[k] = p.angles[k] + d * f; } if (g_view.own && !c.above) a[0] = g_view.pitch, a[1] = g_view.yaw; if (!c.above) for (int k = 0; k < 3; ++k) a[k] += p.sway[k] + (c.sway[k] - p.sway[k]) * f;
    static const bool turn = strstr(vita_args(), "vita_look"); if (turn) { static const float T[][2] = { { 0, 0 }, { 60, 0 }, { -60, 0 }, { 0, 55 }, { 0, -40 }, { 60, 50 }, { -60, 50 }, { 60, -40 }, { -60, -40 }, { 180, 0 } }; static uint64_t from; if (!from) from = now; const float *t = T[(now - from) / 3000000 % 10]; a[0] += t[1]; a[1] += t[0]; } // a check: another way every three seconds
    const float sp = sinf(a[0] * RAD), cp = cosf(a[0] * RAD), sy = sinf(a[1] * RAD), cy = cosf(a[1] * RAD), sr = sinf(a[2] * RAD), cr = cosf(a[2] * RAD); v.fwd[0] = cp * cy; v.fwd[1] = cp * sy; v.fwd[2] = -sp; v.left[0] = sr * sp * cy - cr * sy; v.left[1] = sr * sp * sy + cr * cy; v.left[2] = sr * cp; v.up[0] = cr * sp * cy + sr * sy; v.up[1] = cr * sp * sy - sr * cy; v.up[2] = cr * cp;
    if (c.held && p.held && !c.above) { float q0[4], q1[4], q[4], m[3][4]; AnglesToQuat(p.angles, q0); AnglesToQuat(c.angles, q1); mixQ(q0, q1, f, q); axes(q, m); for (int k = 0; k < 3; ++k) v.fwd[k] = m[k][0], v.left[k] = m[k][1], v.up[k] = m[k][2]; } // a scene's camera may look straight up or down, where the three angles jump
    if (!c.above) { v.eye[2] += p.bob[0] + (c.bob[0] - p.bob[0]) * f; const float side = p.bob[1] + (c.bob[1] - p.bob[1]) * f; for (int k = 0; k < 3; ++k) v.eye[k] -= v.left[k] * side; }
    const float fov = p.fov + (c.fov - p.fov) * f; v.tanY = tanf(fov * RAD / 2) * 0.75f; v.tanX = v.tanY * 960 / 544; v.dt = dt; if (c.above) v.exposure = c.exposure; memcpy(v.sun, c.sun, 16); memcpy(v.sunDir, c.sunDir, 12);
    if (c.fogs) { static float from[9], fog[9], part; static unsigned seen; if (seen != c.fogs) { memcpy(from, seen ? fog : c.fog, sizeof from); seen = c.fogs; part = 0; } part = c.fogTime > 0 ? fminf(1, part + dt / c.fogTime) : 1; for (int k = 0; k < 9; ++k) { const bool d = k == 1 || k == 2; const float a = d && from[k] ? 1 / from[k] : from[k], b = d && c.fog[k] ? 1 / c.fog[k] : c.fog[k], x = a + (b - a) * part; fog[k] = d && x ? 1 / x : x; } v.fog = fog; } v.blur = p.blur + (c.blur - p.blur) * f;
    { const SceneFilter &a = p.filter, &b = c.filter; GfxFilter &o = v.filter; o.kind = b.kind; o.mat = b.mat; o.over = b.over; o.overBy = b.overBy; const bool same = a.kind == b.kind; for (int k = 0; k < 3; ++k) o.p[k] = same && b.p[k] >= a.p[k] ? a.p[k] + (b.p[k] - a.p[k]) * f : b.p[k]; if (b.kind == GF_CAM1 || b.kind == GF_CAM2) o.p[1] = b.p[1], o.p[2] = b.p[2]; for (int i = 0; i < 2; ++i) { v.flare[i].quads = b.flare[i].quads; memcpy(v.flare[i].at, b.flare[i].at, 12); v.flare[i].strength = a.flare[i].strength + (b.flare[i].strength - a.flare[i].strength) * f; } }
    { static int own = -2; if (own == -2) own = gfxLook(g_menuLevel ? "int_frontend_default" : s_name); const int to = g_vision.to, ms = g_vision.ms; __sync_synchronize(); v.look = to < 0 ? own : to; v.lookFrom = g_vision.from < 0 ? own : g_vision.from; v.lookPart = to < 0 || ms <= 0 ? 1 : fminf(1, (now - g_vision.at) / (ms * 1000.0f)); }
    vita_fx_start(v, f, c, p);
    static float dogTo; while (const char *e = vita_event_next()) { const int k = gfxLights(e, true); if (!strcmp(e, "ZPO")) gfxLights("pl1", true); if (!strcmp(e, "dog_start")) dogTo = 1; if (!strcmp(e, "dog_stop")) dogTo = 0; printf("VITA event %s: %d lights\n", e, k); } s_dog += fmaxf(-dt / 7, fminf(dt / 7, dogTo - s_dog)); v.dog = s_dog;
    for (int i = 0; i < c.lights; ++i) (c.light[i].own ? gfxLamp : gfxLight)(c.light[i].number, c.light[i].col);
    int nb = 0; for (int i = 0; i < c.brushes; ++i) { const SceneBrush &b = c.brush[i]; const int w = p.brushOf[b.ent]; float q[4], o[3]; if (w >= 0 && p.brush[w].model == b.model && p.brush[w].flips == b.flips && (memcmp(p.brush[w].org, b.org, 12) || memcmp(p.brush[w].q, b.q, 16)) && near3(p.brush[w].org, b.org)) mixQ(p.brush[w].q, b.q, f, q), mix3(p.brush[w].org, b.org, f, o); else memcpy(q, b.q, 16), memcpy(o, b.org, 12); GfxBrush &g = s_brush[nb++]; g.model = b.model; g.vec = vecOf(b.ent); g.always = b.always; axes(q, g.m); for (int k = 0; k < 3; ++k) g.m[k][3] = o[k]; }
    const bool cam = g_cam.on && gfxCamWanted(); if (cam) // the security camera sees the room from elsewhere
    {
        GfxView w = v; const float y = g_cam.ang[1] * RAD, x = g_cam.ang[0] * RAD, z = g_cam.ang[2] * RAD, sp = sinf(x), cp = cosf(x), sy = sinf(y), cy = cosf(y), sr = sinf(z), cr = cosf(z); for (int k = 0; k < 3; ++k) w.eye[k] = g_cam.org[k]; w.fwd[0] = cp * cy; w.fwd[1] = cp * sy; w.fwd[2] = -sp; w.left[0] = sr * sp * cy - cr * sy; w.left[1] = sr * sp * sy + cr * cy; w.left[2] = sr * cp; w.up[0] = cr * sp * cy + sr * sy; w.up[1] = cr * sp * sy - sr * cy; w.up[2] = cr * cp; w.tanY = tanf(g_cam.fov * RAD / 2); w.tanX = w.tanY * (vita_mp() ? gfxCamShape() : 960 / 544.0f); gfxCam(&w);
    }
    else gfxCam(nullptr);
    if (g_menuLevel) films(); { const float (*q)[3][4]; static unsigned looked; if (const int many = looked != n ? gfxRoomThings(&q) : 0) // is everything where it stood when the Mac drew the room
    {
        looked = n; int there = 0, gone = -1; for (int i = 0; i < many; ++i) { const int was = there; for (int k = 0; k < c.things; ++k) { const SceneThing &t = c.thing[k]; if (fabsf(t.org[0] - q[i][0][3]) > 0.3f || fabsf(t.org[1] - q[i][1][3]) > 0.3f || fabsf(t.org[2] - q[i][2][3]) > 0.3f) continue; float e[3][4]; axes(t.q, e); float d = 0; for (int r = 0; r < 3; ++r) for (int s = 0; s < 3; ++s) d += fabsf(e[r][s] - q[i][r][s]); if (d < 0.05f) { ++there; break; } } if (there == was && gone < 0) gone = i; }
        static int said = -1; if (there != said) { said = there; printf("VITA room: %d of %d things are at their places", there, many); if (gone >= 0) printf("; not the one at %.1f %.1f %.1f", q[gone][0][3], q[gone][1][3], q[gone][2][3]); printf("\n"); } gfxRoomFits(there == many);
    } }
    ++g_scenesShown; const uint64_t t0 = vita_now_us(); int nm = 0, bones = 0;
    for (int i = 0; i < c.things && nm < 250; ++i)
    {
        const SceneThing &t = c.thing[i]; const int w = p.of[t.ent]; const SceneThing *u = w >= 0 ? &p.thing[w] : nullptr; if (u && (u->count != t.count || u->flips != t.flips || !near3(u->org, t.org) || p.model[u->first].shape != c.model[t.first].shape)) u = nullptr;
        float o[3], q[4], lo[3], hi[3], e[3][4]; if (u) mix3(u->org, t.org, f, o), mixQ(u->q, t.q, f, q); else memcpy(o, t.org, 12), memcpy(q, t.q, 16); for (int k = 0; k < 3; ++k) lo[k] = o[k] + t.lo[k] - 48, hi[k] = o[k] + t.hi[k] + 48; if (!cam && !gfxSeen(lo, hi)) continue; g_sceneSeen[t.ent] = 3; if (!t.posed) continue; for (int k = 0; k < 3; ++k) lo[k] += 48, hi[k] -= 48; axes(q, e); if (t.size != 1) for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) e[k][j] *= t.size; for (int k = 0; k < 3; ++k) e[k][3] = o[k];
        for (int k = 0; k < t.count && nm < 256; ++k)
        {
            const SceneModel &m = c.model[t.first + k]; const int many = m.bone < 0 ? 1 : gfxBones(m.shape); if (bones + many > BONES) break; GfxModel &g = s_model[nm]; const float (*rest)[3][4] = m.bone < 0 ? nullptr : restOf(m.shape); if (m.bone >= 0 && !rest) continue; float (*out)[3][4] = s_bone + bones; const SceneBone *from = m.bone < 0 ? nullptr : c.bone + m.bone, *was = from && u && p.model[u->first + k].bone >= 0 && p.model[u->first + k].shape == m.shape ? p.bone + p.model[u->first + k].bone : nullptr;
            if (!from) memcpy(out[0], e, 48); else pose(was, from, f, rest, e, many, out);
            g.shape = m.shape; g.owner = t.ent; g.ground = t.ground[2] > 0 ? t.ground : nullptr; g.film = t.ent < 1024 ? g_film[t.ent] : 0; g.vec = vecOf(t.ent); g.bones = out; g.still = !from; g.ready = from; g.hot = t.hot && c.infrared; bones += many; memcpy(g.lo, lo, 12); memcpy(g.hi, hi, 12); memcpy(g.hide, m.hide, 20); for (int a = 0; a < 3; ++a) g.light[a] = t.light[a]; ++nm;
        }
    }
    for (int i = 0; i < g_stillGroups; ++i) { const SceneStillGroup &h = g_stillGroup[i]; if (!gfxSeen(h.lo, h.hi)) continue; for (int k = 0; k < h.count && nm < 256; ++k) { const SceneStill &t = g_still[h.of[k]]; if (t.shape < 0) continue; GfxModel &g = s_model[nm++]; g.shape = t.shape; g.owner = SCENE_IDS + i; g.bones = &t.m; g.still = true; g.ready = g.hot = false; g.ground = nullptr; memset(g.hide, 0, 20); for (int a = 0; a < 3; ++a) g.light[a] = t.m[a][3], g.lo[a] = t.m[a][3] - 40, g.hi[a] = t.m[a][3] + 40; } } // the client scripts' lamps
    if (g_gfxSet.loose) nm += vita_loose_show(s_model + nm, 256 - nm, s_brush, &nb, SCENE_BRUSHES, v.eye, now, c.span); // what was shot off or thrown about
    int ng = 0; if (s_gunOn && c.gun_.models && !c.above) // the hands and the gun, seen from the eye
    {
        const SceneGun &G1 = c.gun_, &G0 = p.gun_; const bool mix = G0.models == G1.models && G0.turn == G1.turn; float o[3], q[4], e[3][4], w[3][4]; if (mix) mix3(G0.org, G1.org, f, o), mixQ(G0.q, G1.q, f, q); else memcpy(o, G1.org, 12), memcpy(q, G1.q, 16); axes(q, e); for (int k = 0; k < 3; ++k) e[k][3] = o[k], w[k][0] = v.fwd[k], w[k][1] = v.left[k], w[k][2] = v.up[k], w[k][3] = v.eye[k]; float h[3][4]; times(w, e, h); int shape[4]; bool all = true; gfxGunLook(G1.look); for (int i = 0; i < G1.models; ++i) all &= (shape[i] = gfxGun(G1.model[i].name, G1.model[i].hide)) >= 0;
        for (int i = 0; i < G1.models && all; ++i)
        {
            const SceneGun::Model &m = G1.model[i]; const int sh = shape[i], many = gfxBones(sh); const float (*base)[8] = gfxBase(sh); if (bones + many > BONES || many > m.bones) continue; float (*out)[3][4] = s_bone + bones; bones += many;
            const float (*rest)[3][4] = base ? gunRest(sh, G1.model[i].name, base, many) : nullptr; if (base && !rest) continue; pose(mix ? p.bone + G0.model[i].bone : nullptr, c.bone + m.bone, f, rest, h, many, out);
            GfxModel &g = s_gunModel[ng++]; g.shape = sh; g.owner = 0; g.bones = out; g.still = false; g.ready = base; g.hot = false; g.ground = nullptr; memcpy(g.hide, m.hide, 20); memcpy(g.light, v.eye, 12);
        }
    }
    s_build += ((vita_now_us() - t0) / 1000.0f - s_build) * 0.05f;
    static const char *const blink = strstr(vita_args(), "vita_blink"); if (blink) // a check: the gun's reflections (vita_blink 2: the menu's room as a picture, 3: its smooth edges) go on and off every two seconds; what each costs, from the same place
    {
        static bool &on = strstr(blink, "vita_blink 2") ? g_gfxSet.room : strstr(blink, "vita_blink 3") ? g_gfxSet.smooth : g_gfxSet.shine; static uint64_t from; static double sum[2], sumc[2]; static int many[2], turns; const uint64_t t = vita_now_us(); if (!from) from = t; if (t - from > 700000) sum[on] += g_gfxStats.gpu, sumc[on] += g_gfxStats.cpu, ++many[on];
        if (t - from > 2000000) { from = t; on = !on; if (++turns % 4 == 0) { printf("VITA blink: with gpu %.3f cpu %.3f ms (%d), without gpu %.3f cpu %.3f ms (%d)\n", sum[1] / many[1], sumc[1] / many[1], many[1], sum[0] / many[0], sumc[0] / many[0], many[0]); sum[0] = sum[1] = sumc[0] = sumc[1] = 0; many[0] = many[1] = 0; } }
    }
    if (const char *r = strstr(vita_args(), "vita_room")) roomSay(v, nm, nb, r + 9);
    const VitaTest &T = g_vitaTest; const GfxStats &G = g_gfxStats; static float fr, cpu, gpu; fr += (G.frame - fr) * 0.05f; cpu += (G.cpu - cpu) * 0.05f; gpu += (G.gpu - gpu) * 0.05f;
    if (g_menuLevel || g_menuOver ? !s_menu : g_hudOn) gfxFlatDraw(c.hud, n > 1 ? &p.hud : nullptr, f);
    if (const char *no = gfxGunTrouble()) { static uint64_t from; if (!from) from = now; if (now - from < 30000000) gfxBox(0, 520, 960, 24, DARK), gfxText(8, 522, ORANGE, "No gun: %s", no); }
    if (s_figures) { gfxBox(0, 0, 960, 44, DARK); gfxText(8, 2, WHITE, "%.0f pictures/s  cpu %.1f + %.1f ms  gpu %.1f ms  engine step %.1f ms (worst %.0f)", fr > 0 ? 1000 / fr : 0, cpu, s_build, gpu, T.mean, T.worst); gfxText(8, 22, GREY, "round %d  %d zombies  %d points  health %d  %s %d/%d  draws %d  triangles %d  moving %d", T.round, T.alive, T.score, T.health, c.gun, c.clip, c.stock, G.draws, G.tris, nm); }
    gfxFrame(&v, s_brush, nb, s_model, nm, s_gunModel, ng);
    { static const char *const w = strstr(vita_args(), "vita_slow"); if (w && (w[10] == '2' || G.smooth)) sceKernelDelayThread(20000); } // a check: slow with smooth edges (1), slow in any case (2)
    if (g_menuLevel && G.room && g_gfxSet.smooth) // smooth edges must not cost the menu its 60 pictures: slow for nine seconds (the first fifteen do not count): without them; if that is no faster, they were not the reason and come back for good
    {
        static uint64_t from, first; static int many, slow, state; static float with; if (!first) first = from = now; ++many; if (state < 2 && now - from > 3000000) { const float rate = many * 1e6f / (now - from); from = now; many = 0;
            if (state == 0) { slow = now - first > 15000000 && rate < 56 ? slow + 1 : 0; with = slow == 1 ? rate : fmaxf(with, rate); if (slow == 3) g_gfxRough = true, state = 1, slow = 0; } else if (++slow == 3) { state = 2; g_gfxRough = rate > with + 3; printf("VITA smooth edges: %.1f pictures a second with them, %.1f without: %s until the next start\n", with, rate, g_gfxRough ? "left out" : "kept"); } }
    }
    static uint64_t said; static int k; if (now - said > 10000000) { said = now; ++k; static const bool heavy = strstr(vita_args(), "vita_heavy 1"); g_gfxHeavy = heavy; if (strstr(vita_args(), "vita_calls 0")) g_gfxSame = g_gfxRuns = false; else if (strstr(vita_args(), "vita_calls 2")) g_gfxSame = g_gfxRuns = k & 1; /* tests: without the joining of like with like; every 10 seconds in turn */ vita_cgame_say(); vita_fx_say(); videoSay(); { const int (*b)[2] = G.by; printf("VITA draws: walls %d (%d triangles), moving walls %d (%d), still models %d (%d), moving models %d (%d), laid over %d (%d), guns %d (%d)\n", b[0][0], b[0][1], b[1][0], b[1][1], b[2][0], b[2][1], b[3][0], b[3][1], b[4][0], b[4][1], b[5][0], b[5][1]); } printf("VITA picture: %.1f a second, cpu %.2f ms + %.2f for %d moving models (%d bones), gpu %.2f, rooms %d%s, draws %d, triangles %d, %d zombies coarser, the rest by %d, at %.0f %.0f %.0f yaw %.0f pitch %.0f; behind the engine %d ms; the engine gives %.2f ms a step for the picture (worst %.1f) + %.2f for the gun (worst %.1f) + %.2f for the display (worst %.1f, %d quads, %d changes of picture)\n", fr > 0 ? 1000 / fr : 0, cpu, s_build, nm, bones, gpu, G.cells, G.room ? G.smooth ? " (drawn on the Mac, smooth)" : " (drawn on the Mac)" : "", G.draws, G.tris, G.coarse, G.ease, v.eye[0], v.eye[1], v.eye[2], a[1], a[0], (int)((now - c.at) / 1000), g_sceneMs[0], g_sceneMs[2], g_sceneMs[1], g_sceneMs[3], g_hudMs[0], g_hudMs[1], c.hud.quads, c.hud.runs); g_sceneMs[2] = g_sceneMs[3] = g_hudMs[1] = 0; if (k == 2 || k % 12 == 0) vita_memory_say("with the picture"); fflush(stdout); }
}
static char s_map[64];
// The multiplayer game's main menu: flat pictures alone.
static void front(float dt)
{
    const unsigned n = g_scenes; __sync_synchronize(); const Scene &c = g_scene[(n - 1) % SCENES], &p = n > 1 ? g_scene[(n - 2) % SCENES] : c; const uint64_t now = vita_now_us(); const float f = fmaxf(0, fminf(1, (now - c.at) / (c.span * 1000))); pad(dt, nullptr); if (!s_menu) gfxFlatDraw(c.hud, n > 1 ? &p.hud : nullptr, f);
    static float fr, cpu, gpu; const GfxStats &G = g_gfxStats; fr += (G.frame - fr) * 0.05f; cpu += (G.cpu - cpu) * 0.05f; gpu += (G.gpu - gpu) * 0.05f; if (s_figures) gfxText(8, 2, WHITE, "%.0f pictures/s  cpu %.1f ms  gpu %.1f ms  menus %.1f ms", fr > 0 ? 1000 / fr : 0, cpu, gpu, g_hudMs[0]); gfxFrame(nullptr, nullptr, 0);
    static uint64_t said; if (now - said > 10000000) { said = now; printf("VITA picture: %.1f a second, cpu %.2f ms, gpu %.2f; the menus %.2f ms a step (worst %.1f), %d quads, %d changes of picture\n", fr > 0 ? 1000 / fr : 0, cpu, gpu, g_hudMs[0], g_hudMs[1], c.hud.quads, c.hud.runs); g_hudMs[1] = 0; fflush(stdout); }
}
// ---- the film while a level loads: Treyarch's before the main menu, the map's own before a map ----
// As in the original it runs to its end, the ready level waits; then a button ends it, and the game's menu "pregame" says so for a moment.
volatile int g_opening; extern volatile bool g_vitaWaits; static HudList s_skip; static bool s_intro, s_filmed; int vita_left(void); enum { NEED = 21 << 10 }; /* KB of main memory a level still takes once its picture is open (Kino: 19 MB, most of it the threads' stacks) */ static volatile bool s_leave;
void vita_film_hold(void) { if (!s_intro) vita_hud_skip(s_skip); __sync_synchronize(); if (g_opening == 1) g_opening = 2; const uint64_t t = vita_now_us(); while (g_opening == 2) sceKernelDelayThread(10000); printf("VITA film: the level waited %.1f s for its end\n", (vita_now_us() - t) / 1e6); }
static void opening(void)
{
    static unsigned old = ~0u; static bool over; static uint64_t since; SceCtrlData c; vita_read_pad(&c); const unsigned hit = c.buttons & ~old; old = c.buttons; const bool ready = g_opening == 2, press = hit & (SCE_CTRL_START | SCE_CTRL_CROSS); if (ready && !since) since = vita_now_us();
    if (!over && (press && (ready || s_intro))) over = true, videoStop(); if (!over && !videoOn()) over = true; if (over && ready) { videoStop(); gfxFrame(nullptr, nullptr, 0); g_opening = 0; return; }
    if (g_opening == 3) { videoStop(); gfxFrame(nullptr, nullptr, 0); g_opening = 0; return; } // everybody is in (scene.cpp)
    const SceGxmTexture *t = videoPicture(); { static bool looked; if (t && !looked) { looked = true; vita_memory_say("with the film"); if (!ready && vita_left() < NEED) { printf("VITA film: %d KB left, the level needs %d: no film\n", vita_left(), NEED); t = nullptr; over = true; videoStop(); } } } gfxScreen(t); if (over) gfxText(16, 516, GREY, "%s", g_vitaStep); // the film's last picture stays
    if (ready && s_skip.quads && s_skip.quads < 256) { static uint8_t a[1024]; static bool kept; if (!kept) { kept = true; for (int i = 0; i < s_skip.quads * 4; ++i) a[i] = s_skip.v[i].c >> 24; } const float s = (vita_now_us() - since) * 1e-6f, f = s < 3 ? 1 : fmaxf(0, 1 - (s - 3) / 3); for (int i = 0; i < s_skip.quads * 4; ++i) s_skip.v[i].c = (s_skip.v[i].c & 0xFFFFFF) | (uint32_t)(a[i] * f) << 24; gfxFlatDraw(s_skip, nullptr, 1); }
    gfxFrame(nullptr, nullptr, 0);
}
static int loop(SceSize, void *)
{
    if (g_opening) { char p[96]; snprintf(p, sizeof p, "ux0:data/blackops/video/%s%s.mp4", s_intro ? "treyarch" : s_name, s_intro ? "" : "_load"); const unsigned room = videoRoom(); if (room < 20 << 20) { printf("VITA film: only %u KB for its pictures: no film\n", room >> 10); g_opening = 0; } else if (!videoPlay(p, false, true)) g_opening = 0; else s_filmed = true; }
    uint64_t last = vita_now_us(); for (;;) { const uint64_t t = vita_now_us(); const float dt = fminf(0.1f, (t - last) * 1e-6f); last = t; if (s_leave) { videoStop(); gfxFinish(); g_opening = 0; return 0; } if (g_opening) { opening(); static int n; if (++n % 200 == 0) fflush(stdout); continue; } if (g_vitaOver) { gfxFinish(); vita_restart(); } if (g_scenes >= 2) { static bool on; if (!on) on = true, vita_loading_end(); if (g_front) front(dt); else frame(dt); continue; }
        pad(dt, nullptr); if (s_filmed) { if (g_vitaWaits) gfxText(16, 516, GREY, "%s", g_vitaStep); gfxFrame(nullptr, nullptr, 0); continue; } /* between the film and the first picture: black */ if (vita_loading_draw()) { gfxFrame(nullptr, nullptr, 0); sceKernelDelayThread(50000); static int k; if (++k % 60 == 0) fflush(stdout); continue; } gfxText(16, 516, GREY, "%s, %d seconds", g_vitaStep, (int)(t / 1000000)); gfxFrame(nullptr, nullptr, 0); sceKernelDelayThread(100000); static int k; if (++k % 30 == 0) fflush(stdout); }
}
void gfxFlatPool(unsigned bytes); bool gfxWindows(void);
// Without a map: the pictures of the menus alone, and a large store for them.
static bool openFront(void)
{
    s_name[0] = 0; if (!gfxOpen()) { printf("VITA no picture: %s\n", g_gfxError); return false; } vita_screen_close(); gfxWindows(); gfxFlatPool(48 << 20); vita_show_start(); if (!gfxFlatLoad("ux0:data/blackops/gfx/mp.2d")) { printf("VITA no display: %s\n", g_gfxError); return false; }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE); sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START); g_scene = (Scene *)calloc(SCENES, sizeof(Scene)); vita_memory_say("with the picture open"); return g_scene;
}
static SceUID s_thread = -1; static bool vita_show_read(const char *map, uint64_t t); static unsigned needs(const char *map);
// The interrogations between the missions (so_narrative1_frontend ...) are the main menu's room with scripts of their own (Com_LoadLevelFastFiles): the picture is that of the level in the name's last part.
const char *vita_art(const char *map) { if (strncmp(map, "so_", 3)) return map; const char *q = strchr(map + 3, '_'); return q && q[1] ? q + 1 : map; }
// Opens the picture and reads the map's pack; false: no pack or no room (the test goes on with the map from above).
bool vita_show_open(const char *map)
{
    for (int k = 0; k < ITEMS; ++k) s_first[k] = ITEM[k].i ? *ITEM[k].i : *ITEM[k].b; settings(false); vita_volumes_read(); s_watch |= g_vitaWatch; if (g_front) return openFront(); snprintf(s_name, sizeof s_name, "%s", map); s_intro = !strcmp(map, "frontend"); map = vita_art(map); snprintf(s_map, sizeof s_map, "ux0:data/blackops/gfx/%s.pak", map); if (FILE *f = fopen(s_map, "rb")) fclose(f); else { printf("VITA no picture: no %s\n", s_map); return false; }
    const uint64_t t = vita_now_us(); if (!gfxOpen()) { printf("VITA no picture: %s\n", g_gfxError); return false; } for (int i = 0; i < 4; ++i) { gfxText(16, 516, GREY, "loading: the picture"); gfxFrame(nullptr, nullptr, 0); } gfxFinish(); vita_screen_close(); // its video memory is needed
    { const char *a = vita_args(); g_opening = strstr(a, "vita_film") || !(g_vitaWatch || strstr(a, "vita_back")); } if (!gfxGuns(strstr(vita_args(), "vita_mission 1") /* the engine's own settings do not exist yet */ ? "ux0:data/blackops/gfx/spguns" : vita_mp() ? "ux0:data/blackops/gfx/mpguns" : "ux0:data/blackops/gfx/guns")) printf("VITA no guns in the picture: no video memory\n"); { char l[80]; snprintf(l, sizeof l, "ux0:data/blackops/gfx/%s.looks", vita_mp() ? "mp" : strstr(vita_args(), "vita_mission 1") ? "sp" : "zm"); if (!s_intro && !gfxLooks(l)) printf("VITA no looks for the guns: %s\n", l); } if (vita_mp()) { static char type[16] = "tdm"; const char *a = strstr(vita_args(), "+set g_gametype "); if (a) sscanf(a + 16, "%15s", type); else if (FILE *f = strstr(vita_args(), "+set vita_match 1") ? fopen("ux0:data/blackops/match.txt", "r") : nullptr) { static char l[1200]; while (fgets(l, sizeof l, f)) sscanf(l, "g_gametype %15s", type); fclose(f); } if (vita_loading_open(map, type) && !gfxFlatFirst("ux0:data/blackops/gfx/mp.2d")) printf("VITA no loading page: %s\n", g_gfxError); } g_videoKeep = needs(map); // before the film: its player takes what it finds
    vita_show_start(); if (vita_show_read(map, t)) return true; s_leave = true; if (s_thread >= 0) sceKernelWaitThreadEnd(s_thread, nullptr, nullptr); return false;
}
// What the level's files will take of the video memory, in whole blocks.
static unsigned sizeOf(const char *map, const char *kind) { char d[64]; snprintf(d, sizeof d, "ux0:data/blackops/gfx/%s.%s", map, kind); SceIoStat st; return sceIoGetstat(d, &st) < 0 ? 0 : ((unsigned)st.st_size + 0x7FFFF) & ~0x3FFFFu; }
static unsigned needs(const char *map) { unsigned n = gfxArt(s_map); for (const char *k : { "env", "2d", "fx", "room" }) n += vita_mp() && *k == '2' ? 8 << 20 : sizeOf(map, k); return n; }
// While the picture's thread shows the film.
static bool vita_show_read(const char *map, uint64_t t)
{
    if (!gfxLoad(s_map)) { printf("VITA no picture: %s\n", g_gfxError); return false; } printf("VITA picture: %s read in %.1f s, %u KB of video memory, %u KB of main memory\n", s_map, (vita_now_us() - t) / 1e6, g_gfxStats.video >> 10, g_gfxStats.memory >> 10);
    if (strstr(vita_args(), "vita_hog")) sceKernelDelayThread(2500000); // a check (video.cpp): a card as slow as the real one, the film has its pictures by now
    { char d[64]; snprintf(d, sizeof d, "ux0:data/blackops/gfx/%s.env", map); if (!gfxEnv(d) && !s_intro) printf("VITA no reflections: %s\n", d); }
    if (s_intro) { char d[64]; snprintf(d, sizeof d, "ux0:data/blackops/gfx/%s.room", map); const uint64_t t1 = vita_now_us(); if (gfxRoom(d)) printf("VITA room: %s read in %.1f s\n", d, (vita_now_us() - t1) / 1e6); else printf("VITA no room picture: %s\n", g_gfxError); }
    { char d[64]; snprintf(d, sizeof d, "ux0:data/blackops/gfx/%s.2d", vita_mp() ? "mp" : map); /* all maps of the multiplayer game share one, read as needed (gfx.cpp) */ if (!gfxFlatLoad(d)) printf("VITA no display: %s\n", g_gfxError); }
    { char d[64]; snprintf(d, sizeof d, "ux0:data/blackops/gfx/%s.fx", map); if (!gfxFxLoad(d) && !s_intro) printf("VITA no effects: %s\n", g_gfxError); }
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE); sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START); g_scene = (Scene *)calloc(SCENES, sizeof(Scene)); if (!g_scene) { printf("VITA no room for the scene\n"); return false; } g_videoKeep = 0; vita_memory_say("with the picture open"); return true;
}
void vita_show_start(void) { const SceUID t = s_thread = sceKernelCreateThread("picture", loop, 0x10000100 - 10, 128 << 10, 0, SCE_KERNEL_CPU_MASK_USER_0, nullptr); if (t >= 0) sceKernelStartThread(t, 0, nullptr); else printf("VITA no picture thread: %08x\n", t); }
