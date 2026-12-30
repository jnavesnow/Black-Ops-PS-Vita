// shaders/maker.c: turns our own shaders (shaders/*.cg) into the chip's programs, once, in the emulator (shaders/make.sh).
// It needs Sony's compiler, libshacccg.suprx, from the owner's own copy; neither it nor this program goes into the game.
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/shacccg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <malloc.h>
int _newlib_heap_size_user = 128 << 20;
unsigned int sceUserMainThreadStackSize = 1 << 20;
#define D "ux0:data/shaders/"
static SceShaccCgSourceFile src;
static SceShaccCgSourceFile *open_cb(const char *n, const SceShaccCgSourceLocation *f, const SceShaccCgCompileOptions *o, const char **e) { return &src; }
static void *get(unsigned n) { return malloc(n); }
int main(void) {
    FILE *log = fopen(D "log.txt", "w"); int bad = 0;
    int st = 0; SceUID m = sceKernelLoadStartModule("ur0:data/libshacccg.suprx", 0, NULL, 0, NULL, &st); fprintf(log, "compiler %08x\n", m); fflush(log);
    if (m >= 0) {
        sceShaccCgSetDefaultAllocator(get, free);
        FILE *l = fopen(D "list.txt", "r"); char line[512]; /* out profile(v f) source macros... */
        while (l && fgets(line, sizeof line, l)) {
            char *w[24]; int n = 0; for (char *t = strtok(line, " \r\n"); t && n < 24; t = strtok(NULL, " \r\n")) w[n++] = t; if (n < 3) continue;
            char p[256]; snprintf(p, sizeof p, D "%s", w[2]); FILE *f = fopen(p, "rb"); if (!f) { fprintf(log, "no %s\n", p); bad++; continue; }
            fseek(f, 0, SEEK_END); long s = ftell(f); rewind(f); char *b = malloc(s + 1); fread(b, 1, s, f); b[s] = 0; fclose(f); src.fileName = w[2]; src.text = b; src.size = s;
            SceShaccCgCompileOptions o; sceShaccCgInitializeCompileOptions(&o); o.mainSourceFile = w[2]; o.targetProfile = *w[1] == 'v' ? SCE_SHACCCG_PROFILE_VP : SCE_SHACCCG_PROFILE_FP; o.entryFunctionName = "main";
            o.macroDefinitions = (const char *const *)(w + 3); o.macroDefinitionCount = n - 3; o.optimizationLevel = 3; o.useFastmath = 1; o.useFastint = 1; o.useFastprecision = 0; o.locale = SCE_SHACCCG_ENGLISH; o.performanceWarnings = 0; o.warningLevel = 1;
            SceShaccCgCallbackList c; sceShaccCgInitializeCallbackList(&c, SCE_SHACCCG_TRIVIAL); c.openFile = open_cb;
            const SceShaccCgCompileOutput *r = sceShaccCgCompileProgram(&o, &c, 0); fprintf(log, "%s: %d bytes\n", w[0], r && r->programData ? (int)r->programSize : 0);
            for (int i = 0; r && i < r->diagnosticCount; i++) fprintf(log, "  %s(%d): %s\n", w[0], r->diagnostics[i].location ? (int)r->diagnostics[i].location->lineNumber : 0, r->diagnostics[i].message);
            if (r && r->programData) { snprintf(p, sizeof p, D "%s.gxp", w[0]); f = fopen(p, "wb"); fwrite(r->programData, 1, r->programSize, f); fclose(f); } else bad++;
            if (r) sceShaccCgDestroyCompileOutput(r); free(b); fflush(log);
        }
    } else bad++;
    fprintf(log, "done, %d bad\n", bad); fclose(log); sceKernelExitProcess(0); return 0;
}
