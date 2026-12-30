// The counting build (tools/build.py --count): how often each piece of code runs, written for llvm-profdata. The compiler's own
// runtime does not exist for the Vita; this writes the same file (raw format 10): header, functions, counters, names.
#ifdef VITA_COUNT
#include <stdint.h>
#include <stdio.h>
#include <string.h>
extern "C" {
extern char __start___llvm_prf_data[], __stop___llvm_prf_data[], __start___llvm_prf_names[], __stop___llvm_prf_names[]; extern uint64_t __start___llvm_prf_cnts[], __stop___llvm_prf_cnts[];
extern const uint64_t __llvm_profile_raw_version; int __llvm_profile_runtime = 0;
}
__attribute__((no_profile_instrument_function)) void vita_count_zero() { memset(__start___llvm_prf_cnts, 0, (char *)__stop___llvm_prf_cnts - (char *)__start___llvm_prf_cnts); }
__attribute__((no_profile_instrument_function)) void vita_count_write(const char *path)
{
    FILE *f = fopen(path, "wb"); if (!f) { printf("VITA count: no file\n"); return; }
    const uint64_t data = (__stop___llvm_prf_data - __start___llvm_prf_data) / 48, names = __stop___llvm_prf_names - __start___llvm_prf_names, cnts = __stop___llvm_prf_cnts - __start___llvm_prf_cnts;
    const uint64_t h[16] = { (uint64_t)255 << 56 | (uint64_t)'l' << 48 | (uint64_t)'p' << 40 | (uint64_t)'r' << 32 | (uint64_t)'o' << 24 | (uint64_t)'f' << 16 | (uint64_t)'R' << 8 | 129, __llvm_profile_raw_version, 0, data, 0, cnts, 0, 0, 0, names,
        (uint32_t)((uintptr_t)__start___llvm_prf_cnts - (uintptr_t)__start___llvm_prf_data), 0, (uint32_t)(uintptr_t)__start___llvm_prf_names, 0, 0, 2 };
    const char zero[8] = {}; bool ok = fwrite(h, 8, 16, f) == 16; ok &= fwrite(__start___llvm_prf_data, 48, data, f) == data; ok &= fwrite(__start___llvm_prf_cnts, 8, cnts, f) == cnts; ok &= fwrite(__start___llvm_prf_names, 1, names, f) == names;
    if (names & 7) fwrite(zero, 1, 8 - (names & 7), f); fclose(f); printf("VITA count: %u functions, %u counters%s\n", (unsigned)data, (unsigned)cnts, ok ? "" : ", not all written"); fflush(stdout);
}
#endif
#ifdef VITA_COUNT
// Calls that go to the system or walk memory, by the place that makes them, on the server thread while it runs a step.
#include "bo1_web_prelude.h"
#include <universal/profile.h>
#include <algorithm>
#include <pthread.h>
#define NOCOUNT __attribute__((no_profile_instrument_function))
struct Place { const char *what; unsigned from; unsigned calls; unsigned long long bytes; }; static Place s_place[4096];
NOCOUNT static void note(const char *what, const void *ret, unsigned bytes)
{
    if (!g_svProfThread || vita_self() != g_svProfThread) return; const unsigned from = (unsigned)ret & ~1u; unsigned h = (from * 2654435761u) >> 20;
    for (int i = 0; i < 64; ++i, h = (h + 1) & 4095) { Place &p = s_place[h]; if (!p.what) { p.what = what; p.from = from; } if (p.from == from && p.what == what) { ++p.calls; p.bytes += bytes; return; } }
}
#define R __builtin_return_address(0)
extern "C" {
void *__real_memset(void *, int, size_t); NOCOUNT void *__wrap_memset(void *a, int b, size_t n) { note("memset", R, n); return __real_memset(a, b, n); }
void *__real_memcpy(void *, const void *, size_t); NOCOUNT void *__wrap_memcpy(void *a, const void *b, size_t n) { note("memcpy", R, n); return __real_memcpy(a, b, n); }
void *__real_memmove(void *, const void *, size_t); NOCOUNT void *__wrap_memmove(void *a, const void *b, size_t n) { note("memmove", R, n); return __real_memmove(a, b, n); }
int __real_memcmp(const void *, const void *, size_t); NOCOUNT int __wrap_memcmp(const void *a, const void *b, size_t n) { note("memcmp", R, n); return __real_memcmp(a, b, n); }
int __real_strcmp(const char *, const char *); NOCOUNT int __wrap_strcmp(const char *a, const char *b) { note("strcmp", R, 0); return __real_strcmp(a, b); }
int __real_vsnprintf(char *, size_t, const char *, va_list); NOCOUNT int __wrap_vsnprintf(char *a, size_t n, const char *f, va_list v) { note("vsnprintf", R, 0); return __real_vsnprintf(a, n, f, v); }
void *__real_malloc(size_t); NOCOUNT void *__wrap_malloc(size_t n) { note("malloc", R, n); return __real_malloc(n); }
int __real_pthread_mutex_lock(pthread_mutex_t *); NOCOUNT int __wrap_pthread_mutex_lock(pthread_mutex_t *m) { note("mutex", R, 0); return __real_pthread_mutex_lock(m); }
int __real_pthread_cond_signal(pthread_cond_t *); NOCOUNT int __wrap_pthread_cond_signal(pthread_cond_t *m) { note("signal", R, 0); return __real_pthread_cond_signal(m); }
int __real_pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *); NOCOUNT int __wrap_pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) { note("wait", R, 0); return __real_pthread_cond_wait(c, m); }
uint64_t __real_vita_now_us(void); NOCOUNT uint64_t __wrap_vita_now_us(void) { note("clock", R, 0); return __real_vita_now_us(); }
int __real_sceKernelDelayThread(unsigned); NOCOUNT int __wrap_sceKernelDelayThread(unsigned n) { note("sleep", R, 0); return __real_sceKernelDelayThread(n); }
void *__real___emutls_get_address(void *); NOCOUNT void *__wrap___emutls_get_address(void *c) { note("tls", R, 0); return __real___emutls_get_address(c); }
void vita_anchor(void);
}
NOCOUNT void vita_note(const char *what, const void *from) { note(what, from, 0); }
__asm__(".globl vita_note\n.thumb_set vita_note, _Z9vita_notePKcPKv"); // the same for places inside extern "C"
NOCOUNT void vita_place_zero() { __real_memset(s_place, 0, sizeof s_place); }
NOCOUNT void vita_place_say(int steps)
{
    static Place p[4096]; __real_memcpy(p, s_place, sizeof p); printf("VITA places: anchor %08x steps %d\n", (unsigned)&vita_anchor & ~1u, steps);
    for (auto &x : p) if (x.what && (x.calls >= (unsigned)steps / 2 || x.bytes / steps >= 512)) printf("VITA place %s %08x calls %.1f bytes %.0f\n", x.what, x.from, (double)x.calls / steps, (double)x.bytes / steps);
    fflush(stdout);
}
#endif
