// Variables of their own per thread (__thread, thread_local). libgcc's version keeps them behind a pthread key whose
// number pthread-embedded draws at random; two equal draws make threads share them, which the emulator showed. This one
// keeps each thread's list in the thread's own kernel slot, and is a few loads instead of a list search.
#include <psp2/kernel/threadmgr.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <malloc.h>
#include <atomic>
extern "C" void *sceKernelGetTLSAddr(int slot);
struct Control { unsigned size, align; std::atomic<unsigned> index; const void *start; };
static constexpr int SLOT = 0x8B, ROOM = 256;   // newlib's own slot is 0x89
static std::atomic<unsigned> s_next{0}; static std::atomic_flag s_busy = ATOMIC_FLAG_INIT;
static inline char *block() { char *v; __asm__("mrc p15, 0, %0, c13, c0, 3" : "=r"(v)); return v; }
static int s_place; // where the slot lies from the thread's block, the same for every thread; 0: not measured yet
extern "C" void vita_tls_check() { printf("VITA tls: slot at %d, the system says %d\n", s_place, (int)((char *)sceKernelGetTLSAddr(SLOT) - block())); }
extern "C" void *__emutls_get_address(Control *c)
{
    unsigned i = c->index.load(std::memory_order_acquire);
    if (__builtin_expect(!i, 0))
    {
        while (s_busy.test_and_set(std::memory_order_acquire)) sceKernelDelayThread(10);
        i = c->index.load(std::memory_order_relaxed);
        if (!i) { i = s_next.fetch_add(1) + 1; if (i >= (unsigned)ROOM) abort(); c->index.store(i, std::memory_order_release); }
        s_busy.clear(std::memory_order_release);
    }
    if (__builtin_expect(!s_place, 0)) s_place = (char *)sceKernelGetTLSAddr(SLOT) - block();
    void ***slot = (void ***)(block() + s_place);
    if (__builtin_expect(!*slot, 0)) *slot = (void **)calloc(ROOM, sizeof(void *));
    void *&v = (*slot)[i];
    if (__builtin_expect(!v, 0)) { v = memalign(c->align < 8 ? 8 : c->align, c->size); if (!v) abort(); if (c->start) memcpy(v, c->start, c->size); else memset(v, 0, c->size); }
    return v;
}
