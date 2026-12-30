#include "mixer.h"
#include <algorithm>
#include <functional>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <arm_neon.h>
#include <pthread.h>
#ifdef __vita__
#include <psp2/io/fcntl.h>
#include <psp2/kernel/processmgr.h>
typedef SceUID File; static File openFile(const char *p) { return sceIoOpen(p, SCE_O_RDONLY, 0); } static int readAt(File f, void *to, unsigned n, uint64_t at) { return sceIoPread(f, to, n, at); } static double now(void) { return sceKernelGetProcessTimeWide() * 0.001; }
#else
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
typedef int File; static File openFile(const char *p) { return open(p, O_RDONLY); } static int readAt(File f, void *to, unsigned n, uint64_t at) { return (int)pread(f, to, n, (off_t)at); } static double now(void) { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec * 1e-6; }
#endif
MixStats g_mix; bool g_mixEchoOn = true; float g_mixBudget = 6.5f; int g_mixLimit = MIX_SLOTS; void (*g_mixWake)(void);
enum { PAGE = 3932, RING = 8, CHUNK = 4, NONE = 0xffff, LONG = 160 << 10 }; // a page: 15 blocks of one channel or 7 of two; sounds longer than LONG are read while they play
static File s_file = -1; static SoundEntry *s_entry; static unsigned s_entries, s_pages, s_free; static uint8_t *s_pool; static uint16_t *s_next, s_freeHead = NONE; static unsigned s_clock;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER; struct Hold { Hold() { pthread_mutex_lock(&s_lock); } ~Hold() { pthread_mutex_unlock(&s_lock); } }; // short: around the voices' table and the store; the mixer holds it for a block
struct Stored { uint16_t first; bool ready, wanted; uint16_t users; unsigned used; }; static Stored *s_stored; // one for each entry
struct Slot
{
    const SoundEntry *e; int voice; bool on, loops, play, paused, dying, ended, begun, speech, hidden, stale; double asked; // hidden: goes on unheard, its blocks are not unpacked (stale until one is again)
    uint16_t page[RING]; volatile unsigned made, eaten; unsigned blockAt; bool allMade; // long sounds: a ring of pages, blockAt: next block of the file to read
    uint16_t cur; unsigned block, blocks; // short ones: the chain of pages; block: next to unpack, counted from the start of the sound
    int pos; long long frames; int16_t pcm[2][520]; // pos: 16.16 in the block in pcm, which holds 4 samples of the one before in front
    double when; int step; float to[2][4], at[2][4], b0, a1, y[2];
};
static Slot s_slot[MIX_SLOTS]; static int s_of[MIX_VOICES]; static int16_t TAP[129][4]; static uint8_t *s_stage; static uint16_t s_ask[256]; static unsigned s_askIn, s_askOut;
static inline int perPage(const SoundEntry *e) { return e->channels == 1 ? 15 : 7; } static inline unsigned blockBytes(const SoundEntry *e) { return 262 * e->channels; } static inline uint8_t *pageOf(unsigned p) { return s_pool + p * PAGE; }

bool mixOpen(const char *pack, void *pool, unsigned bytes)
{
    for (int i = 0; i < MIX_VOICES; ++i) s_of[i] = -1; s_file = openFile(pack); SoundPackHead h; if (s_file < 0 || readAt(s_file, &h, sizeof h, 0) != (int)sizeof h || h.magic != SOUND_MAGIC || h.count > 65000) return false;
    s_entries = h.count; s_entry = (SoundEntry *)malloc(h.count * sizeof(SoundEntry)); s_stored = (Stored *)calloc(h.count, sizeof(Stored)); if (readAt(s_file, s_entry, h.count * sizeof(SoundEntry), sizeof h) != (int)(h.count * sizeof(SoundEntry))) return false;
    s_pool = (uint8_t *)pool; s_pages = bytes / PAGE; if (s_pages > 65000) s_pages = 65000; s_next = (uint16_t *)malloc(s_pages * 2); for (unsigned i = 0; i < s_pages; ++i) s_next[i] = i + 1 < s_pages ? i + 1 : NONE; s_freeHead = 0; s_free = s_pages;
    s_stage = (uint8_t *)malloc(LONG + 8192); for (int i = 0; i <= 128; ++i) // four points round the wanted one (Catmull-Rom)
    {
        const double t = i / 128.0, a = t * t, b = a * t, w[4] = { (-t + 2 * a - b) / 2, (2 - 5 * a + 3 * b) / 2, (t + 4 * a - 3 * b) / 2, (b - a) / 2 }; int sum = 0; for (int k = 0; k < 4; ++k) sum += TAP[i][k] = (int16_t)lrint(w[k] * 16384); TAP[i][1] += 16384 - sum;
    }
    return true;
}
const SoundEntry *mixFind(const char *name)
{
    const uint32_t h = soundHash(name); unsigned lo = 0, hi = s_entries; while (lo < hi) { const unsigned m = (lo + hi) / 2; if (s_entry[m].hash < h) lo = m + 1; else hi = m; } return lo < s_entries && s_entry[lo].hash == h ? &s_entry[lo] : nullptr;
}
// The store. Under s_lock.
static void giveBack(uint16_t first) { while (first != NONE) { const uint16_t n = s_next[first]; s_next[first] = s_freeHead; s_freeHead = first; ++s_free; first = n; } }
static bool room(unsigned pages)
{
    while (s_free < pages)
    {
        int old = -1; for (unsigned i = 0; i < s_entries; ++i) if (s_stored[i].ready && !s_stored[i].users && (old < 0 || (int)(s_stored[i].used - s_stored[old].used) < 0)) old = i;
        if (old < 0) return false; giveBack(s_stored[old].first); s_stored[old].ready = false; s_stored[old].first = NONE;
    }
    return true;
}
static uint16_t take(void) { const uint16_t p = s_freeHead; s_freeHead = s_next[p]; s_next[p] = NONE; --s_free; return p; }
static void done(Slot &s) // the slot is empty again
{
    if (!s.on) return; const int i = s.e - s_entry; if (s.blocks && s.page[0] != NONE) { for (int k = 0; k < RING; ++k) if (s.page[k] != NONE) giveBack(s.page[k]); } else if (s_stored[i].users) --s_stored[i].users; s.on = false; s.voice = -1;
}
static bool isLong(const SoundEntry *e) { return e->stream || e->bytes > LONG; }

void mixStart(int v, const SoundEntry *e, bool loops)
{
    mixStop(v); Hold hold; int k = 0; while (k < MIX_SLOTS && s_slot[k].on) ++k; if (k == MIX_SLOTS) return; Slot &s = s_slot[k]; memset(&s, 0, sizeof s); for (uint16_t &p : s.page) p = NONE;
    s.e = e; s.voice = v; s.loops = loops; s.cur = NONE; s.blocks = e->bytes / blockBytes(e); s.step = 65536; s.b0 = 1; s.asked = now(); s_of[v] = k;
    if (isLong(e)) { if (!room(RING)) { ++g_mix.full; s_of[v] = -1; return; } for (uint16_t &p : s.page) p = take(); ++g_mix.streams; s.on = true; }
    else
    {
        Stored &t = s_stored[e - s_entry]; ++t.users; t.used = ++s_clock; s.on = true; if (t.ready) ++g_mix.hits;
        else if (!t.wanted) { if (s_askIn - s_askOut >= 256) { --t.users; s.on = false; s_of[v] = -1; ++g_mix.full; return; } t.wanted = true; s_ask[s_askIn % 256] = e - s_entry; __sync_synchronize(); ++s_askIn; }
    }
    if (g_mixWake) g_mixWake();
}
static Slot *slotOf(int v) { return s_of[v] < 0 ? nullptr : &s_slot[s_of[v]]; }
double g_mixAt; double mixNow(void) { return now(); } void mixAt(int v, double ms) { Hold h; if (Slot *s = slotOf(v)) s->when = ms; }
void mixPlay(int v) { Hold h; if (Slot *s = slotOf(v)) s->play = true; }
void mixPause(int v, bool on) { Hold h; if (Slot *s = slotOf(v)) s->paused = on; }
void mixStop(int v) { Hold h; if (Slot *s = slotOf(v)) { if (s->begun && !s->ended && !s->paused) s->dying = true; else done(*s); s_of[v] = -1; } } // one that sounds fades within a block
void mixStopAll(void) { for (int i = 0; i < MIX_VOICES; ++i) mixStop(i); }
void mixSet(int v, float pitch, const float dry[2][2], const float wet[2][2], float b0, float a1, bool speech)
{
    Hold h; Slot *s = slotOf(v); if (!s) return; float step = s->e->rate * pitch * (65536 / 48000.0f); s->step = step < 512 ? 512 : step > 262144 ? 262144 : (int)step; s->b0 = b0; s->a1 = a1; s->speech = speech;
    for (int c = 0; c < 2; ++c) for (int k = 0; k < 2; ++k) s->to[c][k] = dry[c][k], s->to[c][2 + k] = wet[c][k]; if (!s->begun) memcpy(s->at, s->to, sizeof s->at);
}
MixState mixState(int v) { Hold h; Slot *s = slotOf(v); return !s ? MIX_NONE : s->ended ? MIX_ENDED : s->begun ? MIX_PLAYING : MIX_LOADING; }
long long mixPlayed(int v) { Hold h; Slot *s = slotOf(v); return !s ? 0 : s->frames; }

// The loader's thread: the streams that run dry first, then what was asked for, then the other streams.
static bool fill(int level)
{
    Slot *s = nullptr; unsigned block, n, slotPage; uint16_t to[CHUNK];
    { Hold h; unsigned least = level; for (Slot &x : s_slot) if (x.on && !x.dying && isLong(x.e) && !x.allMade && x.made - x.eaten <= least && RING - (x.made - x.eaten) >= CHUNK) { if (!s || x.made - x.eaten < least) s = &x, least = x.made - x.eaten; }
      if (!s) return false; block = s->blockAt; slotPage = s->made; n = s->blocks - block; const unsigned most = CHUNK * perPage(s->e); if (n > most) n = most; for (int i = 0; i < CHUNK; ++i) to[i] = s->page[(slotPage + i) % RING]; }
    const SoundEntry *e = s->e; const int per = perPage(e); const unsigned bb = blockBytes(e); const double t = now(); const int got = readAt(s_file, s_stage, n * bb, (uint64_t)e->at * 64 + (uint64_t)block * bb); const float ms = now() - t; g_mix.loadMs += ms; if (ms > g_mix.worstMs) g_mix.worstMs = ms; ++g_mix.loads; g_mix.loadedKb += n * bb >> 10;
    Hold h; if (!s->on || s->e != e || s->made != slotPage || s->page[slotPage % RING] != to[0] || s->blockAt != block) return true; // stopped meanwhile
    if (got != (int)(n * bb)) memset(s_stage, 0, n * bb); const unsigned pages = (n + per - 1) / per; for (unsigned i = 0; i < pages; ++i) memcpy(pageOf(to[i]), s_stage + i * per * bb, (i + 1 < pages ? per : n - i * per) * bb);
    s->blockAt += n; if (s->blockAt >= s->blocks) { if (s->loops) s->blockAt = 0; else s->allMade = true; } s->made += pages; return true;
}
bool mixLoad(void)
{
    if (s_file < 0) return false; if (fill(3)) return true;
    if (s_askOut != s_askIn)
    {
        const unsigned i = s_ask[s_askOut % 256]; ++s_askOut; Stored &t = s_stored[i]; const SoundEntry &e = s_entry[i]; const int per = perPage(&e); const unsigned bb = blockBytes(&e), blocks = e.bytes / bb, pages = (blocks + per - 1) / per;
        { Hold h; if (!t.users) { t.wanted = false; return true; } }
        const double b = now(); const int got = readAt(s_file, s_stage, e.bytes, (uint64_t)e.at * 64); const float ms = now() - b; g_mix.loadMs += ms; if (ms > g_mix.worstMs) g_mix.worstMs = ms; ++g_mix.loads; g_mix.loadedKb += e.bytes >> 10; if (got != (int)e.bytes) memset(s_stage, 0, e.bytes);
        Hold h; t.wanted = false; if (!room(pages)) { ++g_mix.full; for (Slot &s : s_slot) if (s.on && s.e == &e) s.ended = true; return true; }
        uint16_t last = NONE; for (unsigned p = 0; p < pages; ++p) { const uint16_t k = take(); if (last == NONE) t.first = k; else s_next[last] = k; last = k; memcpy(pageOf(k), s_stage + p * per * bb, (p + 1 < pages ? per : blocks - p * per) * bb); } t.ready = true; return true;
    }
    return fill(RING);
}

// MS-ADPCM, one block: 512 frames.
static const int16_t C1[8] = { 256, 512, 0, 192, 240, 460, 392, 0 }, C2[8] = { 0, -256, 0, 64, 0, -208, -232, 0 }; static const int16_t STEP[16] = { 230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230 };
static inline int clip(int v) { return v != (int16_t)v ? v >> 31 ^ 0x7fff : v; }
#define ONE(n, s1, s2, d, c1, c2, to) { const int q = (n); int v = ((s1 * c1 + s2 * c2) >> 8) + ((q ^ 8) - 8) * d; v = clip(v); s2 = s1; s1 = v; *to++ = v; d = STEP[q] * d >> 8; if (d < 16) d = 16; }
static inline int half(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static void unpack1(const uint8_t *in, int16_t *o)
{
    const int c1 = C1[in[0] & 7], c2 = C2[in[0] & 7]; int d = half(in + 1), a1 = half(in + 3), a2 = half(in + 5); *o++ = a2; *o++ = a1; in += 7; for (int i = 0; i < 255; ++i) { const int b = *in++; ONE(b >> 4, a1, a2, d, c1, c2, o) ONE(b & 15, a1, a2, d, c1, c2, o) }
}
static void unpack2(const uint8_t *in, int16_t *l, int16_t *r)
{
    const int c1 = C1[in[0] & 7], c2 = C2[in[0] & 7], k1 = C1[in[1] & 7], k2 = C2[in[1] & 7]; int d = half(in + 2), e = half(in + 4), a1 = half(in + 6), b1 = half(in + 8), a2 = half(in + 10), b2 = half(in + 12); *l++ = a2; *l++ = a1; *r++ = b2; *r++ = b1; in += 14;
    for (int i = 0; i < 510; ++i) { const int b = *in++; ONE(b >> 4, a1, a2, d, c1, c2, l) ONE(b & 15, b1, b2, e, k1, k2, r) }
}
// The next block into pcm: 1 there is one, 0 the sound is over, -1 the card was too slow.
static int next(Slot &s)
{
    const SoundEntry *e = s.e; const int ch = e->channels, per = perPage(e); const uint8_t *from;
    if (s.block >= s.blocks) { if (!s.loops) { for (int c = 0; c < ch; ++c) { memmove(s.pcm[c], s.pcm[c] + 512, 8); memset(s.pcm[c] + 4, 0, 1024); } return 0; } s.block = 0; s.cur = NONE; }
    const unsigned in = s.block % per;
    if (isLong(e)) { if (!in && s.begun && s.cur != NONE) { ++s.eaten; s.cur = NONE; if (g_mixWake) g_mixWake(); } if (s.made == s.eaten) return -1; s.cur = s.page[s.eaten % RING]; }
    else if (!in) s.cur = s.block ? s_next[s.cur] : s_stored[e - s_entry].first;
    from = pageOf(s.cur) + in * blockBytes(e); for (int c = 0; c < ch; ++c) memmove(s.pcm[c], s.pcm[c] + 512, 8); s.stale = s.hidden; if (s.hidden) ; else if (ch == 1) unpack1(from, s.pcm[0] + 4); else unpack2(from, s.pcm[0] + 4, s.pcm[1] + 4);
    if (++s.block >= s.blocks && isLong(e) && s.loops) { ++s.eaten; s.cur = NONE; s.block = 0; if (g_mixWake) g_mixWake(); } return 1; // a round of a long sound starts on a new page
}
static void resample(const int16_t *p, int pos, int step, int n, float *o) // p: the sample at 0; needs one before and two after
{
    const float32x4_t scale = vdupq_n_f32(1 / (16384.0f * 32768.0f)); int i = 0;
    if (step == 65536 && !(pos & 65535)) { p += pos >> 16; const float32x4_t one = vdupq_n_f32(1 / 32768.0f); for (; i < n; i += 4) vst1q_f32(o + i, vmulq_f32(vcvtq_f32_s32(vmovl_s16(vld1_s16(p + i))), one)); return; }
    for (; i < n; i += 4)
    {
        #define TAKE(k) const int32x4_t k = vmull_s16(vld1_s16(p + (pos >> 16) - 1), vld1_s16(TAP[(pos >> 9) & 127])); pos += step;
        TAKE(a) TAKE(b) TAKE(c) TAKE(d)
        const int32x2_t ab = vpadd_s32(vadd_s32(vget_low_s32(a), vget_high_s32(a)), vadd_s32(vget_low_s32(b), vget_high_s32(b))), cd = vpadd_s32(vadd_s32(vget_low_s32(c), vget_high_s32(c)), vadd_s32(vget_low_s32(d), vget_high_s32(d)));
        vst1q_f32(o + i, vmulq_f32(vcvtq_f32_s32(vcombine_s32(ab, cd)), scale));
    }
}
static void muffle(float *x, int n, float b0, float a1, float &y) // SND_DspOnePoleFilterMono: y = b0 x - a1 y, four at once
{
    const float v = -a1, v2 = v * v; const float32x4_t zero = vdupq_n_f32(0); const float pw[4] = { v, v2, v2 * v, v2 * v2 }; const float32x4_t P = vld1q_f32(pw); float32x4_t last = vdupq_n_f32(y);
    for (int i = 0; i < n; i += 4) { float32x4_t a = vld1q_f32(x + i); a = vmlaq_n_f32(a, vextq_f32(zero, a, 3), v); a = vmlaq_n_f32(a, vextq_f32(zero, a, 2), v2); a = vmlaq_f32(vmulq_n_f32(a, b0), P, last); vst1q_f32(x + i, a); last = vdupq_lane_f32(vget_high_f32(a), 1); }
    y = vgetq_lane_f32(last, 0); if (fabsf(y) < 1e-12f) y = 0;
}
static void add(float *to, const float *x, int n, float g, float d) // gain g at the start, d more with each frame
{
    const float first[4] = { g, g + d, g + 2 * d, g + 3 * d }; float32x4_t G = vld1q_f32(first); const float32x4_t D = vdupq_n_f32(4 * d); for (int i = 0; i < n; i += 4) { vst1q_f32(to + i, vmlaq_f32(vld1q_f32(to + i), vld1q_f32(x + i), G)); G = vaddq_f32(G, D); }
}
#define BUF alignas(16) static float
BUF s_dry[2][2][MIX_FRAMES], s_wet[2][MIX_FRAMES]; static bool s_wetUsed; static int s_wetLeft; // dry: 0 what the compressor gets, 1 speech
static void voice(Slot &s)
{
    const SoundEntry *e = s.e; const int ch = e->channels; BUF x[2][MIX_FRAMES + 8]; int at = 0, end = MIX_FRAMES; bool starved = false; if (!s.begun && s.when && g_mixAt && s.when > g_mixAt) { const double wait = (s.when - g_mixAt) * 48; if (wait >= MIX_FRAMES - 4) return; at = (int)wait & ~3; }
    const int from = at; const bool mute = s.begun && (s.hidden || s.stale);     if (!s.begun) { s.begun = true; s.pos = 0; const float ms = now() - s.asked; g_mix.late += (unsigned)ms; memset(s.pcm, 0, sizeof s.pcm); if (next(s) < 0) { s.begun = false; return; } for (int c = 0; c < ch; ++c) memset(x[c], 0, from * 4); }
    if (!s.loops) { const long long left = (long long)(e->frames - s.frames) * 65536 / s.step; if (left < end - from) end = from + (left < 0 ? 0 : (int)left); }
    while (at < end)
    {
        const int limit = (512 - 2) << 16; int n = s.pos >= limit ? 0 : (limit - s.pos + s.step - 1) / s.step; if (n > end - at) n = end - at; // positions whose four points are all there
        if (n && mute) { s.pos += n * s.step; at += n; }
        else if (n) { n = n > 3 ? n & ~3 : n; for (int c = 0; c < ch; ++c) { if (!(n & 3)) resample(s.pcm[c] + 4, s.pos, s.step, n, x[c] + at); else { alignas(16) float t[4]; for (int k = 0; k < n; ++k) { const int q = s.pos + k * s.step; const int16_t *p = s.pcm[c] + 4 + (q >> 16) - 1, *w = TAP[(q >> 9) & 127]; t[k] = (p[0] * w[0] + p[1] * w[1] + p[2] * w[2] + p[3] * w[3]) * (1 / (16384.0f * 32768.0f)); } memcpy(x[c] + at, t, n * 4); } } s.pos += n * s.step; at += n; }
        else { const int r = next(s); if (r < 0) { starved = true; break; } s.pos -= 512 << 16; }
    }
    if (starved) ++g_mix.starved; s.frames += (long long)(at - from) * s.step >> 16; const int n = (at + 3) & ~3; if (!s.loops && at < MIX_FRAMES && !starved) s.ended = true; if (mute) { memset(s.at, 0, sizeof s.at); return; } for (int c = 0; c < ch; ++c) for (int i = at; i < n; ++i) x[c][i] = 0;
    if (s.dying) memset(s.to, 0, sizeof s.to); const bool soft = s.b0 < 0.9999f;
    for (int c = 0; c < ch; ++c)
    {
        if (soft) muffle(x[c], n, s.b0, s.a1, s.y[c]); float *const to[4] = { s_dry[s.speech][0], s_dry[s.speech][1], s_wet[0], s_wet[1] };
        for (int k = 0; k < 4; ++k) { const float a = s.at[c][k], b = s.to[c][k]; if (a > 1e-5f || b > 1e-5f) { add(to[k], x[c], n, a, (b - a) / MIX_FRAMES); if (k > 1) s_wetUsed = true; } s.at[c][k] = b; }
    }
}

// The game's echo (SND_RvFrame): four delay lines, each hears all four early and two of them late. Here at half the rate and a piece at a time, for left and right front only (nothing else is heard with two speakers).
enum { LINE = 16384, HALF = MIX_FRAMES / 2 }; static float *s_line[4]; static unsigned s_lineAt; static MixEcho s_echo; static float s_in[4], s_early[4], s_late[4], s_damp[4], s_down[2], s_up[2];
void mixEcho(const MixEcho &e) { Hold h; s_echo = e; }
static void tap(float *o, const float *line, unsigned at, unsigned delay, float g, int n) { unsigned from = (at - delay) & (LINE - 1); while (n) { int k = LINE - from; if (k > n) k = n; int i = 0; for (; i + 4 <= k; i += 4) vst1q_f32(o + i, vmlaq_n_f32(vld1q_f32(o + i), vld1q_f32(line + from + i), g)); for (; i < k; ++i) o[i] += line[from + i] * g; o += k; n -= k; from = 0; } }
static void smooth(float *x, int n, float gain, float a, float &y) { const float b = (1 - a) * gain; float z = y; for (int i = 0; i < n; ++i) x[i] = z = b * x[i] + a * z; y = fabsf(z) < 1e-12f ? 0 : z; }
static void echo(void)
{
    const MixEcho &e = s_echo; if (s_wetUsed) s_wetLeft = 500; else if (s_wetLeft) --s_wetLeft; if (!s_wetLeft || !e.gain || !g_mixEchoOn) return; if (!s_line[0]) for (float *&l : s_line) l = (float *)calloc(LINE, 4); if (!s_line[3]) return;
    unsigned least = 64; for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { if (e.early[i][j] && e.earlyAt[i][j] < least) least = e.earlyAt[i][j]; if (e.late[i][j] && e.lateAt[i][j] < least) least = e.lateAt[i][j]; } if (least < 1) least = 1;
    BUF in[2][HALF], out[2][HALF]; for (int c = 0; c < 2; ++c) { float32x4_t h = vdupq_n_f32(0.5f * 0.70710677f); for (int i = 0; i < HALF; i += 4) { const float32x4x2_t q = vld2q_f32(s_wet[c] + 2 * i); vst1q_f32(in[c] + i, vmulq_f32(vaddq_f32(q.val[0], q.val[1]), h)); } }
    for (int at = 0; at < HALF; )
    {
        int n = HALF - at; if (n > (int)least) n = least; BUF early[4][64], late[4][64], back[4][64], x[64];
        for (int k = 0; k < 4; ++k)
        {
            memset(early[k], 0, n * 4); memset(late[k], 0, n * 4); for (int j = 0; j < 4; ++j) { if (e.early[k][j]) tap(early[k], s_line[j], s_lineAt, e.earlyAt[k][j], e.early[k][j], n); if (e.late[k][j]) tap(late[k], s_line[j], s_lineAt, e.lateAt[k][j], e.late[k][j], n); }
            smooth(early[k], n, e.earlyTime, e.earlyLpf, s_early[k]); smooth(late[k], n, e.lateTime, e.dampLpf, s_damp[k]);
        }
        const float r = 0.70710677f; for (int i = 0; i < n; ++i) { const float a = late[0][i], b = late[1][i], c = late[2][i], d = late[3][i]; back[3][i] = (a + b) * r; back[2][i] = (a - b) * r; back[1][i] = (d - c) * r; back[0][i] = (d + c) * r; }
        for (int k = 0; k < 4; ++k) // 0 left back, 1 right front, 2 right back, 3 left front
        {
            const float *from = in[k == 1 || k == 2] + at; memcpy(x, from, n * 4); smooth(x, n, 1, e.inputLpf, s_in[k]); for (int i = 0; i < n; ++i) s_line[k][(s_lineAt + i) & (LINE - 1)] = x[i] + back[k][i];
            if (k & 1) { smooth(back[k], n, 1, e.lateLpf, s_late[k]); const float prox = k == 3 ? e.proxL : e.proxR; float *o = out[k == 1] + at; for (int i = 0; i < n; ++i) o[i] = (x[i] * e.dry + back[k][i] * prox + early[k][i] * e.earlyGain) * e.gain; }
        }
        s_lineAt = (s_lineAt + n) & (LINE - 1); at += n;
    }
    for (int c = 0; c < 2; ++c) { float last = s_up[c], *o = s_dry[0][c]; for (int i = 0; i < HALF; ++i) { const float v = out[c][i]; o[2 * i] += (last + v) * 0.5f; o[2 * i + 1] += v; last = v; } s_up[c] = last; }
}
alignas(16) static uint8_t s_master[128], s_noVoice[64]; static bool s_haveMaster; extern "C" void mixMasterChain(float *plain, float *speech, int channel, const void *master, const void *noVoice); // vita/sound.cpp: the game's compressor, tone and limiter
void mixMaster(const void *m, const void *n) { Hold h; memcpy(s_master, m, 96); memcpy(s_noVoice, n, 28); s_haveMaster = true; }
void mixBlock(float *left, float *right)
{
    const double t = now(); memset(s_dry, 0, sizeof s_dry); memset(s_wet, 0, sizeof s_wet); s_wetUsed = false; unsigned n = 0;
    {
        Hold h; int on = 0; float loud[MIX_SLOTS]; if (g_mixLimit < MIX_SLOTS) // too much for this processor: only the loudest are heard
        {
            for (Slot &s : s_slot) if (s.on && s.play && !s.paused && !s.ended) { float v = s.speech ? 10 : 0; for (int c = 0; c < s.e->channels; ++c) for (float g : s.to[c]) v = fmaxf(v, g); loud[on++] = v; } float least = -1; if (on > g_mixLimit) { std::nth_element(loud, loud + g_mixLimit, loud + on, std::greater<float>()); least = loud[g_mixLimit]; }
            for (Slot &s : s_slot) if (s.on) { float v = s.speech ? 10 : 0; for (int c = 0; c < s.e->channels; ++c) for (float g : s.to[c]) v = fmaxf(v, g); s.hidden = v <= least; }
        }
        else for (Slot &s : s_slot) s.hidden = false;
        for (Slot &s : s_slot)
        {
            if (!s.on) continue; const bool ready = isLong(s.e) ? s.made - s.eaten >= 2 || s.allMade || s.begun : s_stored[s.e - s_entry].ready; if (s.play && !s.paused && !s.ended && ready) voice(s), n += !s.hidden; if (s.dying) done(s);
        }
        echo();
    }
    float *to[2] = { left, right }; for (int c = 0; c < 2; ++c) { if (s_haveMaster) mixMasterChain(s_dry[0][c], s_dry[1][c], c, s_master, s_noVoice); else for (int i = 0; i < MIX_FRAMES; ++i) s_dry[1][c][i] += s_dry[0][c][i]; memcpy(to[c], s_dry[1][c], sizeof s_dry[1][c]); }
    ++g_mix.blocks; g_mix.voices += n; if (n > g_mix.most) g_mix.most = n; const float ms = now() - t; g_mix.mixMs += ms; if (ms > g_mix.mixWorst) g_mix.mixWorst = ms;
    static float usual; static int wait; usual += (fminf(ms, 12) - usual) * 0.05f; if (++wait >= 25) { if (usual > g_mixBudget) { g_mixLimit = (int)(n < 9 ? 8 : n * 0.85f); wait = 0; } else if (g_mixLimit < MIX_SLOTS && usual < g_mixBudget * 0.75f) { g_mixLimit += 1 + g_mixLimit / 12; if (g_mixLimit > MIX_SLOTS) g_mixLimit = MIX_SLOTS; wait = 0; } }
}
#ifndef __vita__ // test/mixer.cpp
const SoundEntry *test_entries(void) { return s_entry; }
unsigned test_free(unsigned *all) { *all = s_pages; unsigned n = 0; for (uint16_t p = s_freeHead; p != NONE; p = s_next[p]) ++n; if (n != s_free) return 0; for (unsigned i = 0; i < s_entries; ++i) { if (s_stored[i].users) return 1; if (s_stored[i].ready) for (uint16_t p = s_stored[i].first; p != NONE; p = s_next[p]) ++n; } return n; }
#endif
