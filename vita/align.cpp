// Only in "tools/build.py --align": names every place that reads a word from an address that is not a multiple of four.
// A Vita allows that for single words, not for pairs, blocks and floats (ldrd, ldm, vldr), and the compiler chooses which it uses. The emulator allows all.
#ifdef VITA_ALIGN
#include <stdio.h>
#include <stdint.h>
struct Where { const char *file; uint32_t line, col; }; struct Kind { uint16_t kind, info; char name[1]; };
struct Data { Where w; const Kind *type; unsigned char logAlign, check; };
extern "C" void __ubsan_handle_type_mismatch_v1(Data *d, uintptr_t p)
{
    if (!(p & 3) || !p || d->logAlign < 2) return;
    const uint32_t line = __atomic_exchange_n(&d->w.line, 0u, __ATOMIC_RELAXED); if (!line) return; // each place once
    const char *f = d->w.file; for (const char *c = f; *c; ++c) if (c[0] == 's' && c[1] == 'r' && c[2] == 'c' && c[3] == '/') { f = c + 4; break; }
    printf("VITA align: %s:%u:%u %s %s at %08x\n", f, (unsigned)line, (unsigned)d->w.col, d->check == 1 ? "store" : d->check == 0 ? "load" : "use", d->type->name, (unsigned)p);
}
extern "C" void __ubsan_handle_alignment_assumption(void *, uintptr_t, uintptr_t, uintptr_t) {}
#endif
