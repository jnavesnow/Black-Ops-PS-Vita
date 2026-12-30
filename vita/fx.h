// The game's effects (fx.cpp), for the engine's side: vita/cgame.cpp and the few places in engine/src that ask.
#pragma once
struct orientation_t; struct FxStats { int effects, elems, most, verts, runs, clouds, models, lost, late; float update, make, worst, area; }; extern FxStats g_fxStats; extern volatile unsigned char g_fxBolted[]; // things that effects hang on: the scene keeps their places (scene.cpp)
bool vita_fx_open(void); void vita_fx_step(void); void vita_fx_back(int time); void vita_fx_say(void); void vita_fx_sounds(void); extern volatile int g_fxShot; // a check (vita_hold <ms>): the picture stands still that long after a shot
