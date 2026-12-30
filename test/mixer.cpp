// test/mixer.cpp: the Vita's mixer on the Mac.  build/mixtest <pack.snd> one <name> <out.raw> [pitch] | stress <seconds> | cost
#include "../vita/mixer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
extern "C" void mixMasterChain(float *a, float *b, int, const void *, const void *) { for (int i = 0; i < MIX_FRAMES; ++i) b[i] += a[i]; }
static double now(void) { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
int main(int n, char **a)
{
    static uint8_t pool[10 << 20]; if (const char *b = getenv("BUDGET")) g_mixBudget = atof(b); if (n < 3 || !mixOpen(a[1], pool, sizeof pool)) return 1; static float l[480], r[480];
    if (!strcmp(a[2], "one"))
    {
        const SoundEntry *e = mixFind(a[3]); if (!e) { printf("no such sound\n"); return 1; } const float pitch = n > 5 ? atof(a[5]) : 1; FILE *o = fopen(a[4], "wb"); mixStart(0, e, false); const float dry[2][2] = { { 1, e->channels == 1 ? 1.f : 0 }, { 0, 1 } }, wet[2][2] = {}; mixSet(0, pitch, dry, wet, 1, 0, false); mixPlay(0);
        while (mixState(0) != MIX_ENDED) { while (mixLoad()); mixBlock(l, r); for (int i = 0; i < 480; ++i) { fwrite(&l[i], 4, 1, o); fwrite(&r[i], 4, 1, o); } } fclose(o); printf("%u Hz %u ch %u frames, starved %u\n", e->rate, e->channels, e->frames, g_mix.starved); return 0;
    }
    FILE *f = fopen(a[1], "rb"); SoundPackHead h; fread(&h, sizeof h, 1, f); SoundEntry *all = new SoundEntry[h.count]; fread(all, sizeof *all, h.count, f); extern const SoundEntry *test_entries(void); const SoundEntry *E = test_entries();
    if (!strcmp(a[2], "stress"))
    {
        MixEcho e = {}; for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) e.early[i][j] = 0.5f, e.earlyAt[i][j] = 100 + 37 * i + 91 * j, e.late[i][j] = (i < 2) == (j < 2) ? 0.7f : 0, e.lateAt[i][j] = 60 + 300 * i + 77 * j; e.earlyTime = 0.4f; e.lateTime = 0.6f; e.earlyGain = e.proxL = e.proxR = 0.5f; e.gain = 1; e.lateLpf = e.dampLpf = e.inputLpf = 0.3f; mixEcho(e);
        double peak = 0; const int blocks = atoi(a[3]) * 100; srand(5); bool on[74] = {}; for (int b = 0; b < blocks; ++b)
        {
            for (int k = 0; k < 3; ++k) { const int v = rand() % 74; if (on[v] && rand() % 3) mixStop(v), on[v] = false; else { mixStart(v, &E[rand() % h.count], rand() % 4 == 0); on[v] = true; const float g = (rand() % 100) * 1e-3f, w = rand() % 2 ? 0.03f : 0; const float d[2][2] = { { g, g }, { g, g } }, q[2][2] = { { w, w }, { w, w } }; const bool soft = rand() % 2; mixSet(v, 0.5f + (rand() % 200) * 0.01f, d, q, soft ? 0.4f : 1, soft ? -0.6f : 0, rand() % 5 == 0); mixPlay(v); } if (rand() % 9 == 0) mixPause(v, rand() % 2); }
            for (int k = 0; k < 6 && mixLoad(); ++k); mixBlock(l, r); for (int i = 0; i < 480; ++i) { if (!(fabsf(l[i]) < 100)) { printf("bad value at %d\n", b); return 1; } peak = fmax(peak, fabsf(l[i])); } for (int v = 0; v < 74; ++v) if (on[v] && mixState(v) == MIX_ENDED) mixStop(v), on[v] = false;
        }
        for (int v = 0; v < 74; ++v) mixStop(v); for (int k = 0; k < 900; ++k) mixBlock(l, r); double rest = 0; for (float x : l) rest = fmax(rest, fabsf(x)); printf("peak %.2f, after 9 s of silence %g; voices %.1f most %u, loads %u (%u MB), hits %u, streams %u, starved %u, full %u, mix %.3f ms a block, worst %.2f\n", peak, rest, (double)g_mix.voices / blocks, g_mix.most, g_mix.loads, g_mix.loadedKb >> 10, g_mix.hits, g_mix.streams, g_mix.starved, g_mix.full, g_mix.mixMs / g_mix.blocks, g_mix.mixWorst); extern unsigned test_free(unsigned *all); unsigned p, q = test_free(&p); printf("pages: %u free or stored of %u\n", q, p); return q != p;
    }
    return 1;
}
