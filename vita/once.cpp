// vita/once.cpp: a function's own value ("static X x = ...") is made the first time somebody comes by. When two threads come by at the same moment the second one has to wait until the first is done.
// The C++ library of the Vita SDK does not wait in that case but ends the program (recursive_init_error; seen once, 2026-12-29, while a mission loaded). These three take the place of its own.
#include <psp2/kernel/threadmgr.h>
#include <stdint.h>
extern "C" int sceClibPrintf(const char *, ...);
namespace { struct Making { uint32_t *what; SceUID who; } g_making[16]; } // what is being made right now, and by whom: only to tell a value that needs itself from one that another thread makes
extern "C" int __cxa_guard_acquire(uint32_t *g) {
    uint8_t *const b = (uint8_t *)g; const SceUID me = sceKernelGetThreadId(); // the first byte: it is there; the second: somebody is making it
    for (int waited = 0;; ++waited) {
        if (__atomic_load_n(b, __ATOMIC_ACQUIRE) & 1) return 0;
        uint8_t no = 0;
        if (__atomic_compare_exchange_n(b + 1, &no, (uint8_t)1, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            if (__atomic_load_n(b, __ATOMIC_ACQUIRE) & 1) { __atomic_store_n(b + 1, (uint8_t)0, __ATOMIC_RELEASE); return 0; } // made between the two looks
            for (Making &m : g_making) { uint32_t *none = nullptr; if (__atomic_compare_exchange_n(&m.what, &none, g, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) { m.who = me; break; } }
            return 1;
        }
        for (const Making &m : g_making) if (__atomic_load_n(&m.what, __ATOMIC_ACQUIRE) == g && m.who == me) { sceClibPrintf("VITA fault: a value at %p needs itself to be made\n", (void *)g); return 0; }
        sceKernelDelayThread(waited < 20 ? 50 : 1000);
    }
}
static void done(uint32_t *g) { for (Making &m : g_making) if (__atomic_load_n(&m.what, __ATOMIC_ACQUIRE) == g) { m.who = 0; __atomic_store_n(&m.what, (uint32_t *)nullptr, __ATOMIC_RELEASE); break; } }
extern "C" void __cxa_guard_release(uint32_t *g) { done(g); __atomic_store_n((uint8_t *)g, (uint8_t)1, __ATOMIC_RELEASE); __atomic_store_n((uint8_t *)g + 1, (uint8_t)0, __ATOMIC_RELEASE); }
extern "C" void __cxa_guard_abort(uint32_t *g) { done(g); __atomic_store_n((uint8_t *)g + 1, (uint8_t)0, __ATOMIC_RELEASE); }
