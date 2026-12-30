// What the program prints. This C library has no locks on its files: two threads printing at once, or one flushing while
// another prints, can write past the buffer into whatever lies behind it (it hit the engine's per-thread variables in one start
// of fifty). So stdout is a ring with a lock here, and the screen's thread carries it to log.txt: the engine no longer waits
// for the memory card in the middle of a step, unless the ring is full. stderr goes straight to err.txt.
// The linker sends the calls here (tools/build.py, --wrap).
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
static char s_ring[1 << 16]; static unsigned s_in, s_out; static int s_log = -1, s_err = -1; static bool s_open;
struct Lock { SceKernelLwMutexWork w; void make(const char *n) { sceKernelCreateLwMutex(&w, n, 2 /* recursive */, 0, nullptr); } void on() { if (s_open) sceKernelLockLwMutex(&w, 1, nullptr); } void off() { if (s_open) sceKernelUnlockLwMutex(&w, 1); } };
static Lock s_short, s_card, s_files; // the ring's numbers; the card; the C library's table of open files
extern "C" {
int __real_fflush(FILE *); int __real_fputs(const char *, FILE *); int __real_fputc(int, FILE *); size_t __real_fwrite(const void *, size_t, size_t, FILE *); int __real_vfprintf(FILE *, const char *, va_list); int __real_fclose(FILE *); int __real_printf(const char *, ...);
void vita_files_lock(void) { s_files.on(); }
void vita_files_unlock(void) { s_files.off(); }
void vita_log_out(void)
{
    if (!s_open) return;
    s_card.on();
    for (;;)
    {
        s_short.on(); const unsigned from = s_out % sizeof s_ring; unsigned n = s_in - s_out; s_short.off();
        if (n > sizeof s_ring - from) n = sizeof s_ring - from; if (!n) break;
        sceIoWrite(s_log, s_ring + from, n); s_short.on(); s_out += n; s_short.off();
    }
    s_card.off();
}
void vita_log_open(const char *log, const char *err)
{
    s_log = sceIoOpen(log, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); s_err = sceIoOpen(err, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    __real_fflush(stdout); s_short.make("log"); s_card.make("log card"); s_files.make("files"); s_open = true;
}
}
static void put(FILE *f, const char *p, unsigned n)
{
    if (!s_open) return;
    if (f == stderr) { s_card.on(); sceIoWrite(s_err, p, n); s_card.off(); return; }
    while (n)
    {
        const unsigned k = n < sizeof s_ring / 2 ? n : sizeof s_ring / 2; s_short.on(); const bool fits = sizeof s_ring - (s_in - s_out) >= k;
        if (fits) { const unsigned at = s_in % sizeof s_ring, first = k < sizeof s_ring - at ? k : sizeof s_ring - at; memcpy(s_ring + at, p, first); memcpy(s_ring, p + first, k - first); s_in += k; }
        s_short.off(); if (fits) { p += k; n -= k; } else vita_log_out();
    }
}
static int putv(FILE *f, const char *fmt, va_list a)
{
    char b[1024]; va_list again; va_copy(again, a); const int n = vsnprintf(b, sizeof b, fmt, a);
    if (n >= (int)sizeof b) { if (char *m = (char *)malloc(n + 1)) { vsnprintf(m, n + 1, fmt, again); put(f, m, n); free(m); } } else if (n > 0) put(f, b, n);
    va_end(again); return n;
}
static inline bool ours(FILE *f) { return f == stdout || f == stderr; }
extern "C" {
int __wrap_printf(const char *fmt, ...) { va_list a; va_start(a, fmt); const int n = putv(stdout, fmt, a); va_end(a); return n; }
int __wrap_vprintf(const char *fmt, va_list a) { return putv(stdout, fmt, a); }
int __wrap_vfprintf(FILE *f, const char *fmt, va_list a) { return ours(f) ? putv(f, fmt, a) : __real_vfprintf(f, fmt, a); }
int __wrap_fprintf(FILE *f, const char *fmt, ...) { va_list a; va_start(a, fmt); const int n = ours(f) ? putv(f, fmt, a) : __real_vfprintf(f, fmt, a); va_end(a); return n; }
// one piece, so that lines of two threads do not mix
int __wrap_puts(const char *s) { const size_t n = strlen(s); char b[256]; if (n < sizeof b) { memcpy(b, s, n); b[n] = '\n'; put(stdout, b, n + 1); } else { put(stdout, s, n); put(stdout, "\n", 1); } return 0; }
int __wrap_putchar(int c) { char b = (char)c; put(stdout, &b, 1); return c; }
int __wrap_fputs(const char *s, FILE *f) { if (!ours(f)) return __real_fputs(s, f); put(f, s, strlen(s)); return 0; }
int __wrap_fputc(int c, FILE *f) { if (!ours(f)) return __real_fputc(c, f); char b = (char)c; put(f, &b, 1); return c; }
size_t __wrap_fwrite(const void *p, size_t s, size_t n, FILE *f) { if (!ours(f)) return __real_fwrite(p, s, n, f); put(f, (const char *)p, s * n); return n; }
int __wrap_fflush(FILE *f) { if (!f || ours(f)) { vita_log_out(); return f ? 0 : __real_fflush(f); } return __real_fflush(f); }
int __wrap_fclose(FILE *f) { if (ours(f)) return 0; s_files.on(); const int r = __real_fclose(f); s_files.off(); return r; }
}
// args.txt "logtest": four threads print 20,000 numbered lines each and flush now and then; "logtest old": the same through the C library's own file.
static FILE *s_old; static int s_done, s_ready;
static int talk(SceSize, void *arg)
{
    const int me = *(int *)arg; char l[160];
    __atomic_fetch_add(&s_ready, 1, __ATOMIC_SEQ_CST); while (__atomic_load_n(&s_ready, __ATOMIC_SEQ_CST) < 4) sceKernelDelayThread(100); // all at once
    for (int i = 0; i < 20000; ++i)
    {
        const int n = snprintf(l, sizeof l, "LT %d %05d %.*s\n", me, i, i * 7 % 90, "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghijkl");
        if (s_old) { __real_fwrite(l, 1, n, s_old); if (i % 50 == me) __real_fflush(s_old); } else { fwrite(l, 1, n, stdout); if (i % 50 == me) fflush(stdout); }
    }
    __atomic_fetch_add(&s_done, 1, __ATOMIC_SEQ_CST); return 0;
}
void vita_log_test(bool old)
{
    if (old) { s_old = fopen("ux0:data/blackops/log-old.txt", "w"); setvbuf(s_old, nullptr, _IOFBF, 4096); }
    for (int i = 0; i < 4; ++i) { const SceUID t = sceKernelCreateThread("talk", talk, 0x10000100, 65536, 0, SCE_KERNEL_CPU_MASK_USER_0 << i % 3, nullptr); sceKernelStartThread(t, sizeof i, &i); }
    while (__atomic_load_n(&s_done, __ATOMIC_SEQ_CST) < 4) sceKernelDelayThread(10000);
    if (s_old) __real_fflush(s_old); printf("VITA engine returned: log test done\n"); fflush(stdout);
}
