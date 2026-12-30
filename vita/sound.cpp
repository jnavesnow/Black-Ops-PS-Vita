// vita/sound.cpp: the engine's sound driver (SD_*, sound/snd_driver_xaudio2.h) on vita/mixer.cpp. What the original hands to XAudio2 (levels, pitch, muffling, the room's echo, the compressor's settings) goes to the mixer;
// the sound engine itself (priorities, distances, contexts, snapshots, walls in between) is the game's, unchanged.
#include <sound/snd_driver_xaudio2.h>
#include <sound/snd_stream.h>
#include <sound/snd_db.h>
#include <sound/snd_public_async.h>
#include <sound/snd.h>
#include <sound/snd_utils.h>
#include <sound/snd_bank.h>
#include <sound/snd_dsp.h>
#include <sound/snd_dvar.h>
#include <sound/snd_radverb.h>
#include <sound/snd_occlusion.h>
#include <sound/snd_globals.h>
#include <qcommon/common.h>
#include <win32/win_shared.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/audioout.h>
#include <arm_neon.h>
#include <math.h>
#include "mixer.h"
#include "sound.h"
enum { POOL = 10 << 20 }; bool g_soundOn = true; int g_soundPlace, g_soundLevel; static bool s_ready; static SceUID s_wake; static volatile bool s_run;
static struct { bool exists, started; const SoundEntry *e; } s_voice[SND_MAX_VOICES];
static const snd_radverb *currentEcho(void) { return SND_GetRadverb(SND_GetCurrentReverb()); }

extern "C" void mixMasterChain(float *plain, float *speech, int c, const void *master, const void *noVoice)
{
    static snd_dsp_master_no_voice_state comp[2]; static snd_dsp_master_state state[2]; SND_DspFxMasterNoVoiceSingleChannel(MIX_FRAMES, 48000, plain, (snd_dsp_master_no_voice_params *)noVoice, &comp[c], &g_snd.meters[c]);
    for (int i = 0; i < MIX_FRAMES; i += 4) vst1q_f32(speech + i, vaddq_f32(vld1q_f32(speech + i), vld1q_f32(plain + i))); SND_DspFxMasterSingleChannel(MIX_FRAMES, 48000, speech, (snd_dsp_master_params *)master, &state[c], &g_snd.meters[c]);
}
// for checks in the emulator: "vita_record 20" on the command line writes the first 20 seconds that sound to ux0:data/blackops/record.raw (48000 a second, two channels of 16 bits)
static void record(const int16_t *o)
{
    static int left = -1, n; static char *b; if (left < 0) { const char *a = strstr(GetCommandLineA(), "vita_record "); left = a ? atoi(a + 12) * 25 : 0; if (left && !(b = (char *)malloc(left * 7680))) left = 0; } if (!left || (!n && !g_mix.voices)) return;
    memcpy(b + n++ * 7680, o, 7680); if (--left) return; if (FILE *f = fopen("ux0:data/blackops/record.raw", "wb")) { fwrite(b, 7680, n, f); fclose(f); } free(b); printf("VITA sound: recorded %d s\n", n / 25);
}
static int player(SceSize, void *)
{
    const int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, 2 * MIX_FRAMES, 48000, SCE_AUDIO_OUT_MODE_STEREO); if (port < 0) { printf("VITA sound: no way out, %08x\n", port); return sceKernelExitDeleteThread(0); }
    alignas(16) static float x[2][MIX_FRAMES]; alignas(64) static int16_t out[2][2 * MIX_FRAMES][2]; const float32x4_t full = vdupq_n_f32(32767); int at = 0; static const bool want = strstr(GetCommandLineA(), "vita_record "); static int16_t keep[2][2 * MIX_FRAMES][2]; unsigned rec = 0;
    double heard = mixNow() + 20; // when what is mixed next comes out: the output takes 20 ms at a time and holds one more
    while (s_run)
    {
        for (int half = 0; half < 2; ++half)
        {
            g_mixAt = heard + half * 10; mixBlock(x[0], x[1]); int16_t *o = out[at][half * MIX_FRAMES]; const float on = g_soundOn ? 1 : 0;
            for (int i = 0; i < MIX_FRAMES; i += 4) { int16x4x2_t q; for (int c = 0; c < 2; ++c) q.val[c] = vqmovn_s32(vcvtq_s32_f32(vmulq_n_f32(vmulq_f32(vld1q_f32(x[c] + i), full), on))); vst2_s16(o + 2 * i, q); }
        }
        if (!want) ; else if (!((++rec) & 1)) { memcpy(keep[1], out[at], 3840); record((int16_t *)keep); } else memcpy(keep[0], out[at], 3840);
        sceAudioOutOutput(port, out[at]); at ^= 1; heard += 20; const double real = mixNow() + 20, off = real - heard; heard = fabs(off) > 15 ? real : heard + off * 0.02; // waits until the one before is through; its clock, without the thread's unevenness
    }
    sceAudioOutReleasePort(port); return sceKernelExitDeleteThread(0);
}
static int loader(SceSize, void *) { while (s_run) { SceUInt t = 20000; sceKernelWaitSema(s_wake, 1, &t); while (mixLoad()) ; } return sceKernelExitDeleteThread(0); }
static void wake(void) { sceKernelSignalSema(s_wake, 1); }
bool vita_sound_open(const char *pack) // before SND_Init; false: no sounds on the card, the engine stays silent
{
    static void *pool; if (!pool) { const SceUID b = sceKernelAllocMemBlock("sounds", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, POOL, nullptr); if (b < 0 || sceKernelGetMemBlockBase(b, &pool) < 0) { printf("VITA sound: no memory, %08x\n", b); return false; } }
    return s_ready = mixOpen(pack, pool, POOL);
}
bool vita_sound_start(void) // the pack of the map on the command line; without one the engine stays silent
{
    char path[96], map[48] = ""; if (const char *m = strstr(GetCommandLineA(), "+map ")) sscanf(m + 5, "%47[a-z0-9_]", map); bool vita_mp(void); const char *vita_art(const char *map); const char *const art = vita_art(map); snprintf(path, sizeof path, "ux0:data/blackops/snd/%s.snd", vita_mp() ? "mp" : art == map && strstr(GetCommandLineA(), "vita_mission 1") ? "sp" : art); /* the multiplayer maps share one, so do the missions */ const bool on = vita_sound_open(path); printf("VITA sound: %s %s\n", path, on ? "open" : "is not there"); return on;
}
bool vita_sound_there(void) { return s_ready; }
void vita_sound_say(void) // a line for the log every ten seconds
{
    if (!s_ready || !g_mix.blocks) return; static MixStats old; MixStats n = g_mix; const unsigned b = n.blocks - old.blocks; if (b < 1000) return; const unsigned l = n.loads - old.loads, s = n.hits + n.loads - old.hits - old.loads;
    printf("VITA sound: %.1f voices, most %u, mixing %.2f ms in 10 (worst %.1f); %u from the store, %u read (%.1f ms each, worst %.0f, %u KB); starts waited %.0f ms; ran dry %u, no room %u, at most %d heard at once\n", (double)(n.voices - old.voices) / b, n.most, (n.mixMs - old.mixMs) / b, n.mixWorst, n.hits - old.hits, l, l ? (n.loadMs - old.loadMs) / l : 0, n.worstMs, n.loadedKb - old.loadedKb, s ? (double)(n.late - old.late) / s : 0, n.starved - old.starved, n.full - old.full, g_mixLimit);
    g_mix.most = 0; g_mix.mixWorst = g_mix.worstMs = 0; old = n;
}

// ---- the driver ----
bool __cdecl SD_Xaudio2CanInit() { return true; }
char __cdecl SD_Init()
{
    memset(s_voice, 0, sizeof s_voice); if (!s_ready) return 0; Snd_SetConfigStringsBySpeakerCount(2); for (unsigned i = 0; i < SND_GetSpeakerConfigCount(); ++i) if (Snd_GetSpeakerConfig(i)->speakerCount == 2) { Dvar_SetInt((dvar_s *)snd_speakerConfiguration, i); break; }
    if (!s_run)
    {
        s_run = true; s_wake = sceKernelCreateSema("sounds wanted", 0, 0, 1000, nullptr); g_mixWake = wake;
        const SceUID p = sceKernelCreateThread("sound", player, 64, 64 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr), l = sceKernelCreateThread("sound files", loader, 0x10000100 - 20, 32 << 10, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr); if (p < 0 || l < 0) { printf("VITA sound: no thread %08x %08x\n", p, l); return 0; }
        sceKernelStartThread(p, 0, nullptr); sceKernelStartThread(l, 0, nullptr);
    }
    printf("VITA sound: on\n"); return 1;
}
void SD_Shutdown() { for (int i = 0; i < SND_MAX_VOICES; ++i) SND_StopVoice(i); mixStopAll(); }
void __cdecl SD_TruncateAudioDeviceNames(Font_s *, float, int) {}
unsigned int __cdecl iSND_GetStreamChannel(unsigned int index) { return index; }
void __cdecl iSND_ReleaseStreamBuffer(unsigned int, unsigned int) {}
void __cdecl SD_PreUpdate() // the original's SD_PreUpdate: the room's echo and the compressor's settings
{
    static snd_rv_params p; static snd_rv_state *st; if (!st) { st = (snd_rv_state *)calloc(1, sizeof *st); if (st) SND_RvParamsDefault(&st->params); } SND_RvParamsDefault(&p); p.frameRate = 48000; const snd_radverb *r = currentEcho();
    if (r)
    {
        p.smoothing = r->smoothing; p.earlyTime = r->earlyTime; p.lateTime = r->lateTime; p.earlyGain = r->earlyGain; p.lateGain = r->lateGain; p.lateGainProx[3] = g_snd.proximityLateModifier[0]; p.lateGainProx[1] = g_snd.proximityLateModifier[1]; p.lateGainProx[2] = g_snd.proximityLateModifier[2]; p.lateGainProx[0] = g_snd.proximityLateModifier[3];
        p.returnGain = r->returnGain; p.earlyLpf = r->earlyLpf; p.lateLpf = r->lateLpf; p.inputLpf = r->inputLpf; p.dampLpf = r->dampLpf; for (float &w : p.wallReflect) w = r->wallReflect; p.dryGain = r->dryGain; p.earlySize = r->earlySize; p.lateSize = r->lateSize; p.diffusion = r->diffusion; p.delayMatrix = snd_radverb_matrix->current.color[0];
    }
    static int last; const int now = Sys_Milliseconds(); int frames = (now - last) * 48; last = now; if (frames < 480) frames = 480; if (frames > 4800) frames = 4800; // the original glides once for each 480 frames, here once an update
    if (st)
    {
        SND_RvFrameParam(&p, st, frames); MixEcho e; const snd_rv_params &q = st->params;
        for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { e.early[i][j] = st->earlyReflectionCoefs[i][j]; e.late[i][j] = st->lateReflectionCoefs[i][j]; unsigned a = st->earlyReflectionDelays[i][j] / 2, b = st->lateReflectionDelays[i][j] / 2; e.earlyAt[i][j] = a < 1 ? 1 : a; e.lateAt[i][j] = b < 1 ? 1 : b; }
        e.earlyTime = q.earlyTime; e.lateTime = q.lateTime; e.earlyGain = q.earlyGain; e.proxL = q.lateGainProx[3]; e.proxR = q.lateGainProx[1]; e.dry = q.dryGain; e.gain = q.returnGain; e.earlyLpf = q.earlyLpf * q.earlyLpf; e.lateLpf = q.lateLpf * q.lateLpf; e.inputLpf = q.inputLpf * q.inputLpf; e.dampLpf = q.dampLpf * q.dampLpf; mixEcho(e); // half the rate: a filter's step is two of the original's
    }
    const snd_master *m = SND_GetMasterCurrent(); snd_dsp_master_params a; memset(&a, 0, sizeof a);
    #define SAME(x) a.x = m->x;
    SAME(lowE) SAME(lowG) SAME(lowF) SAME(lowQ) SAME(peak1E) SAME(peak1G) SAME(peak1F) SAME(peak1Q) SAME(peak2E) SAME(peak2G) SAME(peak2F) SAME(peak2Q) SAME(hiE) SAME(hiG) SAME(hiF) SAME(hiQ) SAME(eqG) SAME(limitE) SAME(limitPG) SAME(limitMG) SAME(limitT) SAME(limitR) SAME(limitTA) SAME(limitTR)
    mixMaster(&a, &m->compE);
}
static void sends(int i) // SDXA2_UpdateVoiceSends for two speakers
{
    snd_voice_t *v = &g_snd.voice[i]; if (!g_snd.voiceAliasHash[i]) return; float dry[2][2] = {}, wet[2][2] = {}, b0, a1; const int in = v->pan.input_channel_count, out = v->pan.output_channel_count;
    for (int c = 0; c < in && c < 2; ++c) for (int k = 0; k < 2; ++k) { const float g = Snd_SpeakerMapGetVolume(&v->pan, c, out < 2 ? 0 : k); dry[c][k] = g * v->dryLevel; wet[c][k] = g * v->wetLevel; }
    SND_OcclusionLpfCoef(SND_GetLpfLevel(v), 0.25f, 48000, &b0, &a1); double pitch = SND_GetPitch(v); if (!(pitch > 0)) pitch = 1; mixSet(i, pitch, dry, wet, b0, a1, (v->alias->flags & 0x3000) >> 12 == 2);
}
void __cdecl SD_StopVoice(int i) { if (s_voice[i].exists) mixStop(i); s_voice[i] = {}; }
void __cdecl SD_PauseVoice(int i) { g_snd.voice[i].paused = 1; mixPause(i, true); }
void __cdecl SD_UnpauseVoice(int i) { mixPause(i, false); }
__int64 SD_BO1SamplesPlayed(int i) { return s_voice[i].exists ? mixPlayed(i) : -1; }
void __cdecl SD_UpdateVoice(unsigned int i)
{
    if (!g_snd.voiceAliasHash[i]) return; snd_voice_t *v = &g_snd.voice[i]; if (!s_voice[i].exists) { SND_StopVoice(i); return; } const MixState m = mixState(i); if (m == MIX_ENDED || m == MIX_NONE) { SND_StopVoice(i); return; }
    sends(i); if (!v->startDelay && !v->paused && !s_voice[i].started) s_voice[i].started = true, mixPlay(i);
}
int __cdecl SD_StartAlias(SndStartAliasInfo *info, unsigned int i)
{
    const snd_alias_t *a = info->alias; char stream[260]; const char *name; const bool loops = a->flags & 1; if (SND_IsStream(i)) { SND_AliasGetFileName(a, stream, 256); name = stream; } else name = a->soundFile->u.loadSnd->name;
    const SoundEntry *e = mixFind(name); if (!e) { static int said; if (said++ < 40) printf("VITA sound: not in the pack: %s (%s)\n", name, a->name); return SND_SetPlaybackIdNotPlayed(i); }
    extern int g_vitaStartAt; mixStart(i, e, loops); if (g_vitaStartAt) mixAt(i, g_vitaStartAt); s_voice[i] = { true, false, e }; const unsigned length = loops ? 0 : info->startDelay + (unsigned)((uint64_t)e->frames * 1000 / e->rate); SND_SetSoundFileVoiceInfo(i, e->channels, e->rate, length, 0, SFLS_LOADED); SND_SetVoiceStartInfo(i, info); return info->playbackId;
}
