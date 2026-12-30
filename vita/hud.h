// The game's own display (points, rounds, hints, ammunition) as flat quads: worked out by the engine's thread after each step (hud.cpp), drawn over the picture (show.cpp).
#pragma once
#include <stdint.h>
enum { HUD_QUADS = 2200, HUD_RUNS = 192, HUD_BLUR = 0x7000 /* not a picture: window 1 blurred, over the whole screen */, HUD_FILM = 0x7001 /* the level's film */ };
struct HudVert { float x, y, u, v; uint32_t c; };                        // as gfx.cpp's Vert2; c: red in the lowest byte
struct HudRun { int16_t mat; uint16_t first, count, win; };               // mat: gfxFlat; win: 0 the screen, 1.. a window on a screen in the room (menu.cpp)
struct HudList { int quads, runs; short win[2][2]; /* the windows' size in dots: 1024 x 512, or all of the picture while the terminal is used */ HudRun run[HUD_RUNS]; HudVert v[HUD_QUADS * 4]; };
bool vita_loading_on(void); void vita_loading_go(const char *map, const char *type, const char *args), vita_loading_paint(void), vita_loading_drawn(HudList &h), vita_loading_end(void), vita_loading_waits(void); bool vita_loading_open(const char *map, const char *type), vita_loading_draw(void); /* loading.cpp */ bool vita_front_begin(void); void vita_front_draw(HudList &h); /* front.cpp */ bool vita_hud_skip(HudList &h); // the game's own words under a loading film once the level is ready
void vita_hud_step(HudList &h, float fov, const float *eye = nullptr, const float *angles = nullptr); /* eye, angles: Dead Ops Arcade's camera, for the marks */ extern float g_hudMs[2]; extern bool g_hudOn, g_hudScores; /* the scoreboard is asked for */ // mean and worst of what a step costs the engine
