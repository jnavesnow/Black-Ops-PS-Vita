// what src/web/compat/bo1_platform.h asks of the system, on the Vita
#pragma once
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdint.h>
#define EMSCRIPTEN_KEEPALIVE __attribute__((used))
#ifdef __cplusplus
extern "C" {
#endif
uint64_t vita_now_us(void);
void vita_wait_us(unsigned us);
void vita_log_stack(const char *msg);
unsigned vita_memory_free(void);        // bytes left to malloc
void vita_name_thread(const char *name);
#ifdef __cplusplus
}
#endif
#define VITA_MEMORY (365u << 20)
static inline double bo1_plat_now_ms(void) { return (double)vita_now_us() / 1000.0; }
static inline int bo1_plat_core_count(void) { return 3; }
static inline void bo1_plat_set_thread_name(const char *name) { vita_name_thread(name); }
static inline uint64_t bo1_plat_address_space(void) { return 0x100000000ull; }
static inline uint64_t bo1_plat_memory_total(void) { return VITA_MEMORY; }
// used only by the browser's network rings: a short sleep and a look
static inline void bo1_plat_futex_wait(volatile void *addr, uint32_t expected, double msec)
{
    const double until = bo1_plat_now_ms() + msec;
    while (__atomic_load_n((volatile uint32_t *)addr, __ATOMIC_ACQUIRE) == expected && bo1_plat_now_ms() < until)
        vita_wait_us(1000);
}
static inline void bo1_plat_futex_wake_all(volatile void *addr) { (void)addr; }
static inline void bo1_plat_log_stack(const char *msg) { vita_log_stack(msg); }
