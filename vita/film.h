// The films inside a level (film.cpp).
#pragma once
#include <psp2/gxm.h>
void vita_film_word(const char *w); bool vita_film_notice(int *what); float vita_film_left(void); // the engine's thread
void filmStep(bool still); extern const SceGxmTexture *g_levelFilm;                              // the picture's; null: none
