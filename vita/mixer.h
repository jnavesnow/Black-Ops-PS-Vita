// vita/mixer.h: plays the sounds of a <map>.snd: 48000 Hz, two channels, 480 frames at a time. Knows nothing of the engine (vita/sound.cpp is between them); also builds on the Mac (test/mixer.cpp).
#pragma once
#include "soundpack.h"
enum { MIX_FRAMES = 480, MIX_VOICES = 74, MIX_SLOTS = 96 };
enum MixState { MIX_NONE, MIX_LOADING, MIX_PLAYING, MIX_ENDED };
struct MixEcho { float early[4][4], late[4][4]; unsigned earlyAt[4][4], lateAt[4][4]; float earlyTime, lateTime, earlyGain, proxL, proxR, dry, gain, earlyLpf, lateLpf, inputLpf, dampLpf; }; // the game's room echo, already for half the rate
struct MixStats { unsigned blocks, voices, most, hits, loads, streams, starved, late, full; unsigned loadedKb; float loadMs, worstMs, mixMs, mixWorst; }; // late: ms from a start until its data came (sum); full: no room in the store
bool mixOpen(const char *pack, void *pool, unsigned bytes);        // pool: the store for short sounds and the streams' buffers
const SoundEntry *mixFind(const char *name);
void mixStart(int v, const SoundEntry *e, bool loops);              // gets the data, does not play yet
void mixAt(int v, double ms); extern double g_mixAt; // not before this moment (mixNow); g_mixAt: when the block now being mixed will be heard, 0: starts at once
double mixNow(void); void mixPlay(int v); void mixPause(int v, bool on); void mixStop(int v); void mixStopAll(void);
void mixSet(int v, float pitch, const float dry[2][2], const float wet[2][2], float b0, float a1, bool speech); // [input channel][left, right]; b0, a1: muffled by what is between; speech goes past the compressor
MixState mixState(int v); long long mixPlayed(int v);
void mixEcho(const MixEcho &e); void mixMaster(const void *master, const void *noVoice); // snd_dsp_master_params, snd_dsp_master_no_voice_params
void mixBlock(float *left, float *right);                          // on the sound's thread
bool mixLoad(void);                                                // on the loader's thread: one piece of work, false: nothing to do
extern MixStats g_mix; extern bool g_mixEchoOn; extern float g_mixBudget; extern int g_mixLimit; // ms of 10 the mixing may take: over that the quietest voices go on unheard (g_mixLimit: how many are heard)
extern void (*g_mixWake)(void); // wakes the loader's thread
