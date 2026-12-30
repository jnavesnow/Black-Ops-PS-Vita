// vita/stats.cpp: what one has earned in multiplayer (rank, classes, points) on the memory card. The match does not wait for the card: a thread writes a copy.
// A file is written beside the old one first and takes its place when it is whole, so that a Vita switched off in the middle still has the old one.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include "platform.h"
static struct File { char path[96]; uint8_t *data; int size; volatile bool dirty; } s_file[4]; static SceKernelLwMutexWork s_lock; static SceUID s_sema = -1, s_thread = -1; static volatile bool s_busy;
static bool readWhole(const char *path, void *to, int n) { const SceUID f = sceIoOpen(path, SCE_O_RDONLY, 0); if (f < 0) return false; const bool ok = sceIoLseek(f, 0, SCE_SEEK_END) == n && sceIoLseek(f, 0, SCE_SEEK_SET) == 0 && sceIoRead(f, to, n) == n; sceIoClose(f); return ok; }
static bool put(const char *path, const void *p, int n)
{
    char t[104]; snprintf(t, sizeof t, "%s.new", path); const SceUID f = sceIoOpen(t, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666); if (f < 0) return false;
    bool ok = sceIoWrite(f, p, n) == n; ok = sceIoSyncByFd(f, 0) >= 0 && ok; ok = sceIoClose(f) >= 0 && ok; if (!ok) { sceIoRemove(t); return false; } sceIoRemove(path); return sceIoRename(t, path) >= 0;
}
static int work(SceSize, void *)
{
    static uint8_t *copy; static int room; for (;;)
    {
        sceKernelWaitSema(s_sema, 1, nullptr); for (File &f : s_file) if (f.dirty)
        {
            s_busy = true; sceKernelLockLwMutex(&s_lock, 1, nullptr); if (room < f.size) copy = (uint8_t *)realloc(copy, room = f.size); const int n = f.size; if (copy) memcpy(copy, f.data, n); f.dirty = false; sceKernelUnlockLwMutex(&s_lock, 1); static int said; if ((!copy || !put(f.path, copy, n)) && said++ < 5) printf("VITA save: cannot write %s\n", f.path); s_busy = false;
        }
    }
}
bool vita_save(const char *path, const void *data, int size) // at once back; true: it will be written
{
    if (*path == '/') ++path; if (s_sema < 0) { char d[96]; snprintf(d, sizeof d, "%s", path); if (char *e = strrchr(d, '/')) *e = 0, sceIoMkdir(d, 0777); sceKernelCreateLwMutex(&s_lock, "save", 2, 0, nullptr); s_sema = sceKernelCreateSema("save", 0, 0, 1 << 20, nullptr); s_thread = sceKernelCreateThread("save", work, 0x10000100 + 16, 8192, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (s_thread < 0 || sceKernelStartThread(s_thread, 0, nullptr) < 0) printf("VITA save: no thread\n"); }
    sceKernelLockLwMutex(&s_lock, 1, nullptr); File *to = nullptr; for (File &f : s_file) if (!*f.path || !strcmp(f.path, path)) { to = &f; break; } bool ok = to; if (ok) { if (to->size != size) to->data = (uint8_t *)realloc(to->data, size), to->size = size; ok = to->data; }
    if (ok && (!*to->path || memcmp(to->data, data, size) || to->dirty)) { snprintf(to->path, sizeof to->path, "%s", path); memcpy(to->data, data, size); to->dirty = true; __sync_synchronize(); sceKernelSignalSema(s_sema, 1); } sceKernelUnlockLwMutex(&s_lock, 1); return ok;
}
bool vita_saved_some(const char *path, void *to, int most, int *size) // as much as there is
{
    if (*path == '/') ++path; SceIoStat st; *size = 0; if (sceIoGetstat(path, &st) < 0 || st.st_size > most) return false; *size = (int)st.st_size; return readWhole(path, to, *size);
}
bool vita_saved(const char *path, void *to, int size) { if (*path == '/') ++path; if (readWhole(path, to, size)) return true; char t[104]; snprintf(t, sizeof t, "%s.new", path); return readWhole(t, to, size); }
void vita_save_wait(void) { if (s_thread < 0) return; for (int i = 0; i < 300; ++i) { bool any = s_busy; for (File &f : s_file) any |= f.dirty; if (!any) return; sceKernelDelayThread(10000); } printf("VITA save: the card is too slow\n"); } // before the program ends
