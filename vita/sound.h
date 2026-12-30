// vita/sound.h
#pragma once
bool vita_sound_open(const char *pack); bool vita_sound_start(void); bool vita_sound_there(void); void vita_sound_say(void); extern bool g_soundOn; extern int g_soundPlace, g_soundLevel; // the original's own options: what it is heard with (0 television, 1 headphones), how loud it is listened to (0 quiet, 1 loud)
