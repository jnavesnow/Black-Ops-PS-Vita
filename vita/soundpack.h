// vita/soundpack.h: <map>.snd, written by bake/sound.cpp: head, entries sorted by hash, data (each at a multiple of 64). All sounds are MS-ADPCM, 512 frames in a block of 262 bytes for each channel.
#pragma once
#include <stdint.h>
enum { SOUND_MAGIC = 0x31534F42, SOUND_RATE = 32000 };
struct SoundPackHead { uint32_t magic, count; };
struct SoundEntry { uint32_t hash, at, bytes, frames; uint16_t rate; uint8_t channels, stream; }; // at: in units of 64 bytes
static inline uint32_t soundHash(const char *s) { uint32_t h = 2166136261u; for (; *s; ++s) { const unsigned char c = *s; h = (h ^ (c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? c + 32 : c)) * 16777619u; } return h; }
