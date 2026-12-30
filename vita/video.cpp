// The game's videos through SceAvPlayer: H.264 is decoded by the Vita's video chip into pictures the graphics chip reads as they are (brightness and colour apart); sound goes to a port of its own.
#include <psp2/avplayer.h>
#include <psp2/audioout.h>
#include <psp2/sysmodule.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/stat.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "platform.h"
#include "video.h"
#include "menu.h"
void gfxFinish(void); static SceAvPlayerHandle s_p; static volatile bool s_run; static SceUID s_ear = -1; static SceGxmTexture s_t; static bool s_have; static unsigned s_room, s_joined; static int s_shown; static uint64_t s_from;
static void *take(void *, uint32_t a, uint32_t n) { return memalign(a < 16 ? 16 : a, n); }
static void give(void *, void *p) { free(p); }
struct Frame { void *p; SceUID id; }; static Frame s_f[40];
const char *vita_args(void);
volatile unsigned g_videoKeep; // what the level that is being read still needs of the video memory: a film must not take that (in test 8 the guns had none left on the real Vita)
static unsigned left(bool joined) { SceKernelFreeMemorySizeInfo f; memset(&f, 0, sizeof f); f.size = sizeof f; sceKernelGetFreeMemorySize(&f); return joined ? f.size_phycont : f.size_cdram; }
unsigned videoRoom(void) { const unsigned v = left(false); return left(true) + (v > g_videoKeep ? v - g_videoKeep : 0); }
static void *takeFrame(void *, uint32_t, uint32_t n) // the chip's pictures: video memory in blocks of 256 KB, or main memory that lies in one piece (26 MB nothing else uses) in blocks of 1 MB
{
    Frame *o = nullptr; for (Frame &f : s_f) if (!f.p) { o = &f; break; } if (!o) return nullptr; const unsigned v = (n + 0x3FFFF) & ~0x3FFFFu, m = (n + 0xFFFFF) & ~0xFFFFFu; o->id = -1; unsigned size = v;
    if (left(false) >= g_videoKeep + v) o->id = sceKernelAllocMemBlock("video", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, v, nullptr); if (o->id < 0) { o->id = sceKernelAllocMemBlock("video", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, m, nullptr); size = m; if (o->id >= 0) s_joined += m; }
    if (o->id < 0) { printf("VITA video: no memory for %u KB (%08x)\n", n >> 10, o->id); return nullptr; } sceKernelGetMemBlockBase(o->id, &o->p); const int e = sceGxmMapMemory(o->p, size, (SceGxmMemoryAttribFlags)(SCE_GXM_MEMORY_ATTRIB_READ | SCE_GXM_MEMORY_ATTRIB_WRITE)); if (e < 0) printf("VITA video: memory for the chip: %08x\n", e); s_room += size; return o->p;
}
static void giveFrame(void *, void *p) { for (Frame &f : s_f) if (f.p == p && p) { sceGxmUnmapMemory(p); sceKernelFreeMemBlock(f.id); f.p = nullptr; return; } }
// "vita_hog 10": a check, ten pictures more than the emulator's player takes (the real one keeps more).
static void *s_hog[32]; static void hog(bool on) { int n = 0; if (const char *h = strstr(vita_args(), "vita_hog ")) sscanf(h + 9, "%d", &n); for (int i = 0; i < n && i < 32; ++i) if (on) s_hog[i] = takeFrame(nullptr, 0, 1 << 20); else if (s_hog[i]) giveFrame(nullptr, s_hog[i]), s_hog[i] = nullptr; }
static int ear(SceSize, void *)
{
    int port = -1, was = 0; SceAvPlayerFrameInfo i; while (s_run)
    {
        memset(&i, 0, sizeof i); if (!sceAvPlayerGetAudioData(s_p, &i) || !i.pData) { sceKernelDelayThread(3000); continue; } const int c = i.details.audio.channelCount, n = i.details.audio.size / (2 * (c ? c : 1)), kind = (int)i.details.audio.sampleRate * 4 + c;
        if (kind != was) { if (port >= 0) sceAudioOutReleasePort(port); port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, n, i.details.audio.sampleRate, c > 1 ? SCE_AUDIO_OUT_MODE_STEREO : SCE_AUDIO_OUT_MODE_MONO); was = kind; } if (port >= 0) { static float was = -1; const float v = g_volume[3] * g_volume[4]; if (v != was) { was = v; int l[2]; l[0] = l[1] = (int)(32768 * v * v); sceAudioOutSetVolume(port, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), l); } } if (port >= 0) sceAudioOutOutput(port, i.pData); else sceKernelDelayThread(5000);
    }
    if (port >= 0) sceAudioOutOutput(port, nullptr), sceAudioOutReleasePort(port); return 0;
}
bool videoPlay(const char *path, bool circle, bool sound)
{
    videoStop(); SceIoStat st; if (sceIoGetstat(path, &st) < 0) { printf("VITA video: no %s\n", path); return false; } sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER); SceAvPlayerInitData d; memset(&d, 0, sizeof d); d.memoryReplacement = { nullptr, take, give, takeFrame, giveFrame }; d.basePriority = 0xA0; d.numOutputVideoFrameBuffers = 4; d.autoStart = SCE_TRUE; s_room = s_joined = 0; s_shown = 0; hog(true);
    s_p = sceAvPlayerInit(&d); if (!s_p || (unsigned)s_p >> 16 == 0x806A) { // a handle is an address
        printf("VITA video: player %08x\n", s_p); s_p = 0; return false; } const int e = sceAvPlayerAddSource(s_p, path); if (e < 0) { printf("VITA video: %s: %08x\n", path, e); sceAvPlayerClose(s_p); s_p = 0; return false; } sceAvPlayerSetLooping(s_p, circle ? SCE_TRUE : SCE_FALSE);
    s_run = true; if (sound) { s_ear = sceKernelCreateThread("video sound", ear, 0x10000100 - 20, 16384, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (s_ear >= 0) sceKernelStartThread(s_ear, 0, nullptr); } s_from = vita_now_us(); printf("VITA video: plays %s\n", path); return true;
}
void videoHold(bool on) { if (s_p) on ? sceAvPlayerPause(s_p) : sceAvPlayerResume(s_p); }
void videoStop(void)
{
    if (!s_p) return; videoSay(); s_run = false; if (s_ear >= 0) { sceKernelWaitThreadEnd(s_ear, nullptr, nullptr); sceKernelDeleteThread(s_ear); s_ear = -1; } gfxFinish(); s_have = false; sceAvPlayerStop(s_p); sceAvPlayerClose(s_p); s_p = 0; hog(false);
}
bool videoOn(void) { return s_p && (sceAvPlayerIsActive(s_p) || (!s_have && vita_now_us() - s_from < 2000000)); } // it takes a moment to begin
float videoAt(void) { return s_p ? sceAvPlayerCurrentTime(s_p) * 0.001f : 0; }
const SceGxmTexture *videoPicture(void)
{
    if (!s_p) return nullptr; SceAvPlayerFrameInfo i; memset(&i, 0, sizeof i); if (sceAvPlayerGetVideoData(s_p, &i) && i.pData)
    {
        const int e = sceGxmTextureInitLinear(&s_t, i.pData, SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC1, i.details.video.width, i.details.video.height, 0); if (e < 0) { static bool said; if (!said) said = true, printf("VITA video: picture %ux%u: %08x\n", (unsigned)i.details.video.width, (unsigned)i.details.video.height, e); return s_have ? &s_t : nullptr; }
        sceGxmTextureSetMinFilter(&s_t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&s_t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetUAddrMode(&s_t, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(&s_t, SCE_GXM_TEXTURE_ADDR_CLAMP); if (!s_have) printf("VITA video: first picture %ux%u after %d ms\n", (unsigned)i.details.video.width, (unsigned)i.details.video.height, (int)((vita_now_us() - s_from) / 1000)); s_have = true; ++s_shown;
    }
    return s_have ? &s_t : nullptr;
}
void videoSay(void) { if (s_p) printf("VITA video: %d pictures in %.1f s, %u KB for its pictures, %u of them in main memory\n", s_shown, (vita_now_us() - s_from) / 1e6, s_room >> 10, s_joined >> 10); }
