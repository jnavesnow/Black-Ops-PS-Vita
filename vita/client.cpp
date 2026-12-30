// The part of Kino der Toten's client scripts that the picture needs (clientscripts/zombie_theater.csc, _zombiemode_weapons.csc). The test runs only the server, so what those scripts put into the
// map is done here: the hanging lamps and cage lights that go on with the power, the lights on the boards that show where the box is, the hands of the clock, and the guns that float out of the box.
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <bgame/bg_weapons_def.h>
#include <bgame/bg_weapons.h>
#include <xanim/xmodel.h>
#include <universal/com_math_anglevectors.h>
#include <qcommon/cm_load_obj.h>
#include <psp2/rtc.h>
#include <string>
#include <vector>
#include <map>
#include "scene.h"
#include "gfx.h"
#include "menu.h"
SceneStill g_still[SCENE_STILLS]; SceneStillGroup g_stillGroup[SCENE_STILLS]; volatile int g_stillGroups;
static int s_stills, s_off, s_green, s_lampOn, s_cageOn, s_lampOff; static uint8_t s_kind[SCENE_STILLS]; enum { LAMP, CAGE, HOUR, MINUTE, BOARD }; // BOARD + n: the box is at place n
static const char *const PLACE[9] = { "start_chest_loc", "foyer_chest_loc", "crematorium_chest_loc", "alleyway_chest_loc", "control_chest_loc", "stage_chest_loc", "dressing_chest_loc", "dining_chest_loc", "theater_chest_loc" }; // level._box_locations
static bool s_power, s_clock; static int s_box = -1, s_flash, s_flashFrom; static bool s_lit; static std::vector<int> s_guns; // s_flash: ms between on and off, 0: does not flash

static void turn(SceneStill &t, const float *angles) { float x[3], y[3], z[3]; AngleVectors(angles, x, y, z); for (int r = 0; r < 3; ++r) t.m[r][0] = x[r], t.m[r][1] = -y[r], t.m[r][2] = z[r]; }
static void add(int shape, int kind, const float *org, const float *angles)
{
    if (shape < 0 || s_stills >= SCENE_STILLS) return; SceneStill &t = g_still[s_stills]; s_kind[s_stills++] = kind; t.shape = shape; turn(t, angles); for (int r = 0; r < 3; ++r) t.m[r][3] = org[r];
}
static void boards(int place, bool on) { for (int i = 0; i < s_stills; ++i) if (s_kind[i] >= BOARD && (place < 0 || s_kind[i] == BOARD + place)) g_still[i].shape = on ? s_green : s_off; } // turn_light_green, turn_off_light
static void box(int state) { s_flash = 0; if (state == -1) return boards(-1, false); if (state == 99 || state == 98) { s_flash = state == 99 ? 250 : 300; s_flashFrom = level.time; s_lit = false; return; } if (state < 0 || state > 9) return; boards(-1, false); s_box = state; if (s_power) boards(state, true); } // theater_box_monitor
// What the server tells the client scripts (on the server's thread).
void vita_client_event(const char *what)
{
    if (*what == '-' || (*what >= '0' && *what <= '9')) box(atoi(what));
    if (!strcmp(what, "ZPO")) { s_power = true; if (s_box != -1) box(s_box); for (int i = 0; i < s_stills; ++i) if (s_kind[i] == LAMP && g_still[i].shape == s_lampOff && s_lampOn >= 0) g_still[i].shape = s_lampOn; else if (s_kind[i] == CAGE && s_cageOn >= 0) g_still[i].shape = s_cageOn; } // theater_light_model_swap
    if (!strcmp(what, "pack_clock_start")) s_clock = true;
}
// ---- any map but Kino: the client scripts' own models and lights as those scripts have them (vita_client_own) ----
static bool s_mirror; static struct Mirror { const XModel *model; int still, mover; float org[3], angles[3]; uint8_t seen; } s_own[512]; static bool s_busy[SCENE_STILLS]; static std::vector<const XModel *> s_inBox;
static int place(const float *o) // a still thing's place, with those close by
{
    int groups = g_stillGroups, k = 0; for (int i = 0; i < groups; ++i) { const SceneStillGroup &h = g_stillGroup[i]; if (fabsf(h.at[0] - o[0]) < 64 && fabsf(h.at[1] - o[1]) < 64 && fabsf(h.at[2] - o[2]) < 64) for (int j = 0; j < h.count; ++j) if (!s_busy[h.of[j]]) return s_busy[h.of[j]] = true, h.of[j]; }
    if (s_stills >= SCENE_STILLS) return -1; const int n = s_stills; for (; k < groups; ++k) { const SceneStillGroup &h = g_stillGroup[k]; if (h.count < 24 && fabsf(h.at[0] - o[0]) < 64 && fabsf(h.at[1] - o[1]) < 64 && fabsf(h.at[2] - o[2]) < 64) break; }
    if (k == SCENE_STILLS) return -1; SceneStillGroup &g = g_stillGroup[k]; g_still[n].shape = -1; if (k == groups) { g.count = 0; for (int a = 0; a < 3; ++a) g.at[a] = o[a], g.lo[a] = o[a] - 40, g.hi[a] = o[a] + 40; } else for (int a = 0; a < 3; ++a) g.lo[a] = fminf(g.lo[a], o[a] - 40), g.hi[a] = fmaxf(g.hi[a], o[a] + 40);
    g.of[g.count] = n; __sync_synchronize(); ++g.count; if (k == groups) g_stillGroups = groups + 1; ++s_stills; s_busy[n] = true; return n;
}
static void put(Scene &s, int id, int shape, const int *hide, const float *o, const float *angles, bool other); static int gunShape(const XModel *m);
static void mirror(Scene &s)
{
    static ClientOwn own[512]; static uint8_t turnNo; static int movers; const int n = vita_client_own(own, 512); if (n < 0) return; static const int none[5] = {}; if (!++turnNo) ++turnNo;
    for (int i = 0; i < n; ++i)
    {
        const ClientOwn &q = own[i]; if (q.light) { if (s.lights < SCENE_LIGHTS) s.light[s.lights++] = { q.light, { q.col[0], q.col[1], q.col[2] }, true }; continue; }
        Mirror &m = s_own[q.slot]; m.seen = turnNo; bool box = false; for (const XModel *b : s_inBox) box |= b == q.model; const int shape = q.hidden || box ? -1 : gunShape(q.model); // the guns that float out of the box: floats()
        if (!m.model) { if (shape < 0) continue; m.model = q.model; m.still = place(q.org); m.mover = -1; memcpy(m.org, q.org, 12); memcpy(m.angles, q.angles, 12); if (m.still < 0) { m.model = nullptr; continue; } SceneStill &t = g_still[m.still]; turn(t, q.angles); for (int r = 0; r < 3; ++r) t.m[r][3] = q.org[r]; }
        if (m.mover < 0 && (memcmp(m.org, q.org, 12) || memcmp(m.angles, q.angles, 12))) { if (movers < SCENE_MOVERS) m.mover = movers++; else { SceneStill &t = g_still[m.still]; turn(t, q.angles); for (int r = 0; r < 3; ++r) t.m[r][3] = q.org[r]; memcpy(m.org, q.org, 12); memcpy(m.angles, q.angles, 12); } } // what moves once is drawn between two steps from then on
        if (m.mover >= 0) { g_still[m.still].shape = -1; put(s, SCENE_ENTS + 8 + m.mover, shape, none, q.org, q.angles, false); } else g_still[m.still].shape = shape;
    }
    for (Mirror &m : s_own) if (m.model && m.seen != turnNo) { g_still[m.still].shape = -1; s_busy[m.still] = false; m.model = nullptr; } // taken away
}
static void start(void)
{
    s_mirror = !g_menuLevel && strcmp(Dvar_GetString("mapname"), "zombie_theater");
    s_off = gfxShape("zombie_zapper_cagelight"); s_green = gfxShape("zombie_zapper_cagelight_green"); s_cageOn = gfxShape("zombie_zapper_cagelight_on"); s_lampOff = gfxShape("lights_hang_single"); s_lampOn = gfxShape("lights_hang_single_on_nonflkr"); if (s_green < 0) s_green = s_off;
    const char *p = CM_EntityString(); std::map<std::string, std::string> e; std::string key; bool isKey = true; if (!p) return; if (s_mirror) p = "";
    for (; *p; ++p)
    {
        if (*p == '{') e.clear(), isKey = true; else if (*p == '"') { const char *q = strchr(p + 1, '"'); if (!q) break; if (isKey) key.assign(p + 1, q); else e[key].assign(p + 1, q); isKey = !isKey; p = q; }
        else if (*p == '}')
        {
            float o[3] = {}, a[3] = {}; sscanf(e["origin"].c_str(), "%f %f %f", o, o + 1, o + 2); sscanf(e["angles"].c_str(), "%f %f %f", a, a + 1, a + 2); const std::string &name = e["targetname"], &model = e["model"];
            if (name == "magic_box_loc_light") { for (int i = 0; i < 9; ++i) if (e["script_noteworthy"] == PLACE[i]) add(s_off, BOARD + i, o, a); } // init_board_lights
            else if (e["classname"] == "script_model" && atoi(e["spawnflags"].c_str()) & 2) add(gfxShape(model.c_str()), name == "zom_clock_hour_hand" ? HOUR : name == "zom_clock_minute_hand" ? MINUTE : model == "zombie_zapper_cagelight" ? CAGE : LAMP, o, a);
        }
    }
    int groups = 0; for (int i = 0; i < s_stills; ++i) // those close together are looked for as one
    {
        const float o[3] = { g_still[i].m[0][3], g_still[i].m[1][3], g_still[i].m[2][3] }; SceneStillGroup *g = nullptr; for (int k = 0; k < groups && !g; ++k) { const SceneStillGroup &h = g_stillGroup[k]; if (fabsf(h.at[0] - o[0]) < 64 && fabsf(h.at[1] - o[1]) < 64 && fabsf(h.at[2] - o[2]) < 64) g = &g_stillGroup[k]; }
        if (!g) { g = &g_stillGroup[groups++]; g->count = 0; for (int k = 0; k < 3; ++k) g->at[k] = o[k], g->lo[k] = 1e9f, g->hi[k] = -1e9f; } if (g->count < 24) g->of[g->count++] = i; for (int k = 0; k < 3; ++k) g->lo[k] = fminf(g->lo[k], o[k] - 40), g->hi[k] = fmaxf(g->hi[k], o[k] + 40);
    }
    if (!s_mirror) { __sync_synchronize(); g_stillGroups = groups; }
    static const char *const INBOX[] = { "python_zm", "cz75_zm", "g11_lps_zm", "famas_zm", "spectre_zm", "cz75dw_zm", "spas_zm", "hs10_zm", "aug_acog_zm", "galil_zm", "commando_zm", "fnfal_zm", "dragunov_zm", "l96a1_zm", "rpk_zm", "hk21_zm", "m72_law_zm", "china_lake_zm", "zombie_cymbal_monkey", "ray_gun_zm", "thundergun_zm", "freezegun_zm", "crossbow_explosive_zm" }; // include_weapon(name) in zombie_theater.csc and zombie_pentagon.csc (which has the ballistic knife too)
    for (unsigned i = 1; i < BG_GetNumWeapons(); ++i) { const WeaponVariantDef *v = BG_GetWeaponVariantDef(i); for (const char *n : INBOX) if (v && v->szInternalName && !strcmp(v->szInternalName, n)) s_guns.push_back(i); if (s_mirror && v && v->szInternalName && !strcmp(v->szInternalName, "knife_ballistic_zm")) s_guns.push_back(i); }
    for (int i : s_guns) if (const WeaponDef *d = BG_GetWeaponDef(i); d && d->worldModel && d->worldModel[0]) s_inBox.push_back(d->worldModel[0]);
    printf("VITA client things: %d in %d places, %d guns for the box\n", s_stills, groups, (int)s_guns.size());
}
// useweaponhidetags: the parts that this gun does not have
static void hidden(const XModel *m, const WeaponVariantDef *v, int *to) { memset(to, 0, 20); for (int t = 0; t < 32 && v->hideTags && v->hideTags[t]; ++t) for (int n = 0; n < m->numBones; ++n) if (m->boneNames[n] == v->hideTags[t]) to[n >> 5] |= 0x80000000u >> (n & 31); }
static int gunShape(const XModel *m) { static std::map<const XModel *, int> k; auto i = k.find(m); return i != k.end() ? i->second : k[m] = gfxShape(m->name); }
static void put(Scene &s, int id, int shape, const int *hide, const float *o, const float *angles, bool other)
{
    if (shape < 0 || s.things >= SCENE_MODELS || s.models >= SCENE_MODELS) return; SceneThing &t = s.thing[s.things]; memset(&t, 0, sizeof t); t.ent = id; t.first = s.models; t.count = 1; t.flips = other; t.posed = true; AnglesToQuat(angles, t.q);
    for (int k = 0; k < 3; ++k) t.org[k] = t.light[k] = o[k], t.lo[k] = -40, t.hi[k] = 40; SceneModel &m = s.model[s.models++]; m.ent = id; m.shape = shape; m.bone = -1; memcpy(m.hide, hide, 20); s.of[id] = s.things++;
}
// weapon_floats_up: another gun every 0.05 to 0.3 seconds, up 64 units in 3 seconds
static void floats(Scene &s)
{
    static struct { int ent, from, next, n, gun; bool done; } f[4]; static unsigned dice = 12345; // its own dice: the game's stay as they are
    for (auto &x : f) if (x.ent && !(g_entities[x.ent].s.lerp.eFlags2 & 1 << 15)) x.ent = 0;
    if (s_guns.empty()) return; auto roll = [&]() { dice = dice * 1103515245u + 12345u; return s_guns[(dice >> 16) % s_guns.size()]; };
    for (int i = 64; i < level.num_entities && i < SCENE_ENTS; ++i)
    {
        const gentity_s &e = g_entities[i]; if (!e.r.inuse || e.client || e.s.eType != 6 || !(e.s.lerp.eFlags2 & 1 << 15)) continue; int k = 0; while (k < 4 && f[k].ent != i) ++k; if (k == 4) { for (k = 0; k < 4 && f[k].ent; ++k); if (k == 4) continue; f[k] = { i, level.time, level.time + 50, 0, roll(), false }; }
        auto &x = f[k]; while (!x.done && level.time >= x.next) { if (++x.n >= 39) { x.done = true; break; } x.gun = roll(); x.next += x.n < 20 ? 50 : x.n < 30 ? 100 : x.n < 35 ? 200 : x.n < 38 ? 300 : 50; } if (x.done) continue;
        const float T = fminf(3, (level.time - x.from) * 0.001f), top = 64 / (3 - 2 / 2.0f - 0.9f / 2), z = T < 2 ? top * T * T / 4 : T < 2.1f ? top * (1 + T - 2) : 64 - top * (3 - T) * (3 - T) / 1.8f; // moveto(up 64, 3 s, 2 s faster, 0.9 s slower)
        const WeaponVariantDef *v = BG_GetWeaponVariantDef(x.gun); const WeaponDef *d = BG_GetWeaponDef(x.gun); const XModel *m = d && d->worldModel ? d->worldModel[0] : nullptr; if (!v || !m || !m->boneNames) continue; int hide[5]; hidden(m, v, hide);
        float o[3], a[3]; for (int c = 0; c < 3; ++c) o[c] = e.r.currentOrigin[c], a[c] = e.r.currentAngles[c]; o[2] += z; a[1] += 180; put(s, SCENE_ENTS + k * 2, gunShape(m), hide, o, a, x.n & 1); if (!strcmp(v->szInternalName, "cz75dw_zm")) { for (float &c : o) c -= 3; put(s, SCENE_ENTS + k * 2 + 1, gunShape(m), hide, o, a, x.n & 1); }
    }
}
// Once an engine step, at the end of vita_scene_step.
void vita_client_step(Scene &s)
{
    static bool on; if (!on) { on = true; start(); }
    if (s_flash && level.time - s_flashFrom >= s_flash) s_flashFrom += s_flash, s_lit = !s_lit, boards(-1, s_lit);
    static int next; if (s_clock && level.time >= next) // pack_clock_init, pack_clock_run
    {
        next = level.time + 1000; SceDateTime t; if (sceRtcGetCurrentClockLocalTime(&t) >= 0) { const float sec = t.second, min = t.minute, hour = t.hour % 12; for (int i = 0; i < s_stills; ++i) if (s_kind[i] == HOUR || s_kind[i] == MINUTE) { const float a[3] = { s_kind[i] == HOUR ? -(hour * 30 + (min * 60 + sec) * 30 / 3600) : -(min * 6 + sec * 0.1f), 0, 0 }; turn(g_still[i], a); } }
    }
    floats(s); if (s_mirror) mirror(s);
}
