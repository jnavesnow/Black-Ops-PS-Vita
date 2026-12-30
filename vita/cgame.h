// vita/cgame.h: the client side for sound (cgame.cpp)
#pragma once
void vita_cgame_step(void); void vita_cgame_event(int system, const char *state); void vita_cgame_say(void); extern float g_cgameMs[2]; extern int g_vitaNoteEnt;
int vita_sight(const char **look); // 2 an infrared scope, 3 a guided missile's camera, 0 neither
