// vita/ime.cpp: the Vita's own keyboard
#pragma once
struct SceCommonDialogUpdateParam;
bool vita_ime_open(const char *title, const char *text, int max, bool hidden, bool digits); bool vita_ime_up(void); int vita_ime_result(char *to, int size); void vita_ime_fake(const char *text); /* for checks */ void vita_ime_frame(const SceCommonDialogUpdateParam *target);
