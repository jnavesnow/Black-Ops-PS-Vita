// The films inside a level: a flashback over the whole picture, a television, a car's windows. The scripts start, hold and end them (start3dcinematic, SP 0x007fbd50: the words '<' ';' '.'), ask how long
// they still run and wait for the level's notice "cine_notify" (SP 0x004504E6: 1 it has begun, 0 it has ended). bake/video.sh makes the files; the sound is one of the level's own.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "platform.h"
#include "video.h"
#include "film.h"
static char s_name[64]; static volatile int s_flags; static volatile unsigned s_ask, s_first, s_end; static volatile bool s_hold, s_none; static volatile float s_long, s_at; const SceGxmTexture *g_levelFilm; bool g_levelFilmOver; /* only its last picture is left: for the page, not for the monitors in the room */
static float length(const char *path) // of an mp4 file, from its head; 0: not there
{
    FILE *f = fopen(path, "rb"); if (!f) return 0; static unsigned char b[4096]; const int n = (int)fread(b, 1, sizeof b, f); fclose(f); auto num = [&](int i) { return (unsigned)b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]; };
    for (int i = 0; i + 32 < n; ++i) if (!memcmp(b + i, "mvhd", 4)) { const int k = b[i + 4] ? 24 : 16; const unsigned unit = num(i + k); return unit ? (b[i + 4] ? num(i + k + 8) : num(i + k + 4)) / (float)unit : 0; } return 1;
}
static void path(const char *n, char *to, int size) { snprintf(to, size, "ux0:data/blackops/video/%s.mp4", n); }
// ---- the engine's thread ----
void vita_film_word(const char *w)
{
    if (*w == ';') { s_hold = atoi(w + 1) != 0; return; } char n[64] = "", p[128]; int f = 0; if (*w == '<' && sscanf(w + 1, "%63s %d", n, &f) < 1) return; for (char *c = n; *c; ++c) *c = (char)tolower(*c);
    if (!*n) { if (!*s_name) return; s_name[0] = 0; __sync_synchronize(); ++s_ask; return; } path(n, p, sizeof p); const float l = length(p); if (l <= 0) printf("VITA film: %s is not on the card\n", n); else printf("VITA film: %s, %.1f s%s\n", n, l, f & 2 ? ", in a circle" : "");
    s_none = l <= 0; s_long = l; s_at = 0; s_hold = false; s_flags = f; snprintf(s_name, sizeof s_name, "%s", l > 0 ? n : ""); __sync_synchronize(); ++s_ask;
}
bool vita_film_notice(int *what) // what the level has to be told
{
    static unsigned first, end; if (s_none) { s_none = false; *what = -1; return true; } if (s_first != first) { first = s_first; if (first == s_ask) { *what = 1; return true; } } if (s_end != end) { end = s_end; if (end == s_ask) { *what = 0; return true; } } return false;
}
float vita_film_left(void) { if (!*s_name || s_end == s_ask) return 0; s_hold = false; /* as the original: who asks sets it going */ const float l = s_long - (s_first == s_ask ? s_at : 0); return l > 0 ? l : 0; }
// ---- the picture's thread ----
void filmStep(bool still) // still: the game's clock stands
{
    static unsigned mine; static bool on, held; static uint64_t over; if (mine != s_ask)
    {
        mine = s_ask; __sync_synchronize(); char n[64], p[128]; memcpy(n, s_name, sizeof n); g_levelFilm = nullptr; g_levelFilmOver = false; over = 0; held = false; if (on) videoStop(), on = false; if (*n) { path(n, p, sizeof p); on = videoPlay(p, s_flags & 2, false); if (!on) s_first = s_end = mine; }
    }
    if (!on) return; if (over) { if (vita_now_us() - over > 1000000) g_levelFilm = nullptr, over = 0, videoStop(), on = false; return; } // its last picture stays while the script fades
    const bool hold = (s_hold || still) && s_first == mine; if (hold != held) held = hold, videoHold(hold); const SceGxmTexture *t = videoPicture(); if (t) { g_levelFilm = t; s_at = videoAt(); if (s_first != mine) __sync_synchronize(), s_first = mine; } if (!held && !videoOn()) { over = vita_now_us(); g_levelFilmOver = true; __sync_synchronize(); s_end = mine; if (s_first != mine) s_first = mine; }
}
