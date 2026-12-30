// What was: the last seconds of a multiplayer game, for the killcam. The engine goes back in time for the one who watches (SV_GetArchivedClientInfo) and sends him that moment's things; the server's own things here stay in the present,
// so each step's things are kept as the picture got them, with their bones, packed to 14 bytes a bone (places as fine as 1/32767 of the thing's size); a killcam shows them again.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "scene.h"
enum { STEPS = 320, BYTES = 3584 << 10 }; // 16 seconds; eight players take about 13 KB a step
struct Head { uint16_t things, brushes; }; struct Thing { uint16_t ent, bones; uint8_t count, flags; int16_t q[4]; float size, org[3], r, light[3], range; }; struct Model { int16_t shape; uint16_t bone; int hide[5]; }; struct Bone { int16_t q[4], t[3]; }; struct Brush { uint16_t ent, model; int16_t q[4]; float org[3]; uint32_t flips; };
static uint8_t *s_reel; static struct { int time; unsigned from, bytes; } s_step[STEPS]; static unsigned s_steps, s_at; // s_at: bytes ever written; a step never lies across the end
static void small(const float *q, int16_t *to) { const float d = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3], in = d > 0 ? 32766 / sqrtf(d) : 0; for (int k = 0; k < 4; ++k) to[k] = (int16_t)lrintf(q[k] * in); } // the engine's are of any length
static void large(const int16_t *q, float *to) { for (int k = 0; k < 4; ++k) to[k] = q[k] * (1 / 32767.0f); }
void reelStep(const Scene &s)
{
    if (!s_reel && !(s_reel = (uint8_t *)malloc(BYTES))) return; static bool far; unsigned need = sizeof(Head) + s.brushes * sizeof(Brush) + s.things * sizeof(Thing) + s.models * sizeof(Model); for (int i = 0; i < s.things; ++i) if (s.thing[i].bone0 >= 0) need += s.thing[i].bones * sizeof(Bone); need = (need + 3) & ~3u;
    if (need > BYTES / 16) { if (!far) far = true, printf("VITA reel: a step of %u KB is left out\n", need >> 10); return; } if (s_at % BYTES + need > BYTES) s_at += BYTES - s_at % BYTES;
    auto &S = s_step[s_steps % STEPS]; S.time = s.time; S.from = s_at; S.bytes = need; uint8_t *p = s_reel + s_at % BYTES; s_at += need; ++s_steps; *(Head *)p = { (uint16_t)s.things, (uint16_t)s.brushes }; p += sizeof(Head);
    for (int i = 0; i < s.brushes; ++i, p += sizeof(Brush)) { const SceneBrush &b = s.brush[i]; Brush &o = *(Brush *)p; o.ent = b.ent; o.model = b.model; small(b.q, o.q); memcpy(o.org, b.org, 12); o.flips = b.flips; }
    for (int i = 0; i < s.things; ++i)
    {
        const SceneThing &t = s.thing[i]; Thing &o = *(Thing *)p; p += sizeof(Thing); o.ent = t.ent; o.bones = t.bone0 >= 0 ? t.bones : 0; o.count = t.count; o.flags = t.flips | t.animated << 1 | t.posed << 2 | t.hot << 3; small(t.q, o.q); o.size = t.size; memcpy(o.org, t.org, 12); o.r = t.hi[0]; memcpy(o.light, t.light, 12); o.range = 1;
        for (int k = 0; k < t.count; ++k, p += sizeof(Model)) { const SceneModel &m = s.model[t.first + k]; Model &n = *(Model *)p; n.shape = m.shape; n.bone = m.bone < 0 ? 0xFFFF : m.bone - t.bone0; memcpy(n.hide, m.hide, 20); }
        const SceneBone *b = s.bone + t.bone0; float far = 1; for (int k = 0; k < o.bones; ++k) for (int a = 0; a < 3; ++a) far = fmaxf(far, fabsf(b[k].t[a])); o.range = far; const float in = 32767 / far; for (int k = 0; k < o.bones; ++k, p += sizeof(Bone)) { Bone &n = *(Bone *)p; small(b[k].q, n.q); for (int a = 0; a < 3; ++a) n.t[a] = (int16_t)lrintf(b[k].t[a] * in); }
    }
}
// The things of that time instead of the present ones; the one whose eyes it is seen through stays away. false: nothing of that time.
bool reelShow(Scene &s, int time, int eyes)
{
    int best = -1, off = 1 << 30; for (unsigned i = s_steps > STEPS ? s_steps - STEPS : 0; i < s_steps; ++i) { const auto &S = s_step[i % STEPS]; if (s_at - S.from > BYTES) continue; const int d = abs(S.time - time); if (d <= off) off = d, best = i % STEPS; } if (best < 0 || off > 100) { static int told; if (told != time / 1000) told = time / 1000, printf("VITA reel: nothing of %d (off by %d)\n", time, off); return false; }
    const uint8_t *p = s_reel + s_step[best].from % BYTES; const Head h = *(const Head *)p; p += sizeof h; s.things = s.models = s.bones = s.brushes = 0; memset(s.of, -1, sizeof s.of); memset(s.brushOf, -1, sizeof s.brushOf);
    for (int i = 0; i < h.brushes; ++i, p += sizeof(Brush)) { const Brush &o = *(const Brush *)p; if (s.brushes >= SCENE_BRUSHES) continue; s.brushOf[o.ent] = s.brushes; SceneBrush &b = s.brush[s.brushes++]; b.always = false; b.ent = o.ent; b.model = o.model; b.flips = o.flips; memcpy(b.org, o.org, 12); large(o.q, b.q); }
    for (int i = 0; i < h.things; ++i)
    {
        const Thing &o = *(const Thing *)p; p += sizeof o; const Model *m = (const Model *)p; p += o.count * sizeof(Model); const Bone *b = (const Bone *)p; p += o.bones * sizeof(Bone); if (o.ent == eyes || s.things >= SCENE_MODELS || s.models + o.count > SCENE_MODELS || s.bones + o.bones > SCENE_BONES) continue;
        s.of[o.ent] = s.things; SceneThing &t = s.thing[s.things++]; t.ground[2] = 0; t.ent = o.ent; t.first = s.models; t.count = o.count; t.flips = o.flags & 1; t.animated = o.flags & 2; t.posed = o.flags & 4; t.hot = o.flags & 8; t.size = o.size; memcpy(t.org, o.org, 12); large(o.q, t.q); for (int a = 0; a < 3; ++a) t.lo[a] = -o.r, t.hi[a] = o.r; memcpy(t.light, o.light, 12); t.bone0 = o.bones ? s.bones : -1; t.bones = o.bones;
        for (int k = 0; k < o.count; ++k) { SceneModel &n = s.model[s.models++]; n.ent = o.ent; n.shape = m[k].shape; n.bone = m[k].bone == 0xFFFF ? -1 : s.bones + m[k].bone; memcpy(n.hide, m[k].hide, 20); }
        const float out = o.range / 32767; for (int k = 0; k < o.bones; ++k) { SceneBone &n = s.bone[s.bones++]; large(b[k].q, n.q); n.w = 2; for (int a = 0; a < 3; ++a) n.t[a] = b[k].t[a] * out; }
    }
    return true;
}
void reelSay(void) { if (!s_steps) return; unsigned n = 0, bytes = 0; int first = 0; for (unsigned i = s_steps > STEPS ? s_steps - STEPS : 0; i < s_steps; ++i) { const auto &S = s_step[i % STEPS]; if (s_at - S.from > BYTES) continue; if (!n) first = S.time; ++n; bytes += S.bytes; } printf("VITA reel: %u steps, %.1f s, %.1f KB a step\n", n, (s_step[(s_steps - 1) % STEPS].time - first) / 1000.0f, n ? bytes / 1024.0f / n : 0); }
