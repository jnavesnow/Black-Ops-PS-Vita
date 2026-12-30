// The Vita's own keyboard for the menus' text fields (a password, the name of a class, of a server, a clan tag): the PC has a real one. The field's name and what is in it go in, the new text and "Enter" come back.
#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <psp2/gxm.h>
#include <stdio.h>
#include <string.h>
#include <atomic>
#include "ime.h"
enum { MAX = 64 }; static std::atomic<int> s_state; enum { NONE, ASKED, OPEN, DONE, LEFT }; // ASKED, NONE by the engine's thread, the others by the picture's
static SceWChar16 s_title[MAX], s_was[MAX], s_text[MAX + 1]; static int s_max; static bool s_hidden, s_digits; static char s_fake[MAX];
static void wide(SceWChar16 *o, const char *s, int n) { int i = 0; for (; s[i] && i < n - 1; ++i) o[i] = (unsigned char)s[i]; o[i] = 0; }
void vita_ime_fake(const char *t) { snprintf(s_fake, sizeof s_fake, "%s", t); }
bool vita_ime_open(const char *title, const char *text, int max, bool hidden, bool digits)
{
    if (s_state != NONE) return false; s_max = max > 0 && max < MAX - 1 ? max : MAX - 2; wide(s_title, title, MAX); wide(s_was, text, s_max + 1); s_hidden = hidden; s_digits = digits; if (*s_fake) { wide(s_text, s_fake, s_max + 1); *s_fake = 0; s_state = DONE; return true; } s_state = ASKED; return true;
}
bool vita_ime_up(void) { return s_state != NONE; }
int vita_ime_result(char *o, int n) // 1: the text; -1: left without one; 0: not yet
{
    const int s = s_state; if (s != DONE && s != LEFT) return 0; int k = 0; if (s == DONE) for (int i = 0; s_text[i] && k < n - 1 && k < s_max; ++i) if (const unsigned c = s_text[i]; c >= 32 && c < 256 && c != '@' && c != '^') o[k++] = (char)c; o[k] = 0; s_state = NONE; return s == DONE ? 1 : -1;
}
static bool begin(void)
{
    static bool ready; if (!ready) { ready = true; SceAppUtilInitParam i; SceAppUtilBootParam b; memset(&i, 0, sizeof i); memset(&b, 0, sizeof b); sceAppUtilInit(&i, &b); SceCommonDialogConfigParam c; sceCommonDialogConfigParamInit(&c); int v; if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &v) >= 0) c.language = (SceSystemParamLang)v; if (sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &v) >= 0) c.enterButtonAssign = (SceSystemParamEnterButtonAssign)v; sceCommonDialogSetConfigParam(&c); }
    static SceImeDialogParam p; sceImeDialogParamInit(&p); p.supportedLanguages = 0; p.languagesForced = SCE_FALSE; p.type = s_digits ? SCE_IME_TYPE_NUMBER : SCE_IME_TYPE_BASIC_LATIN; p.option = SCE_IME_OPTION_NO_AUTO_CAPITALIZATION | SCE_IME_OPTION_NO_ASSISTANCE; p.dialogMode = SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL; p.textBoxMode = s_hidden ? SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD : SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
    memset(s_text, 0, sizeof s_text); p.title = s_title; p.maxTextLength = s_max; p.initialText = s_was; p.inputTextBuffer = s_text; const int e = sceImeDialogInit(&p); printf("VITA keyboard: opens, %#x\n", e); return e >= 0;
}
void vita_ime_frame(const SceCommonDialogUpdateParam *target) // the picture's thread, when a picture is drawn and not yet shown
{
    if (s_state == ASKED) s_state = begin() ? OPEN : LEFT; if (s_state != OPEN) return; sceCommonDialogUpdate(target); if (sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED) return;
    SceImeDialogResult r; memset(&r, 0, sizeof r); sceImeDialogGetResult(&r); const bool yes = r.button == SCE_IME_DIALOG_BUTTON_ENTER; sceImeDialogTerm(); printf("VITA keyboard: %s\n", yes ? "a text" : "left"); s_state = yes ? DONE : LEFT;
}
