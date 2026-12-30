// The map's loose objects (vita/loose.cpp): placed models with pad[0] = 2 (bake/bake.cpp, loose()); one that moves is changed in place, its first state is kept. Part of gfx.cpp.
static int16_t s_looseOf[4096]; static struct LooseWas { int at; GpInst in; } *s_looseWas; static int s_looseNow, s_looseRoom;
static void looseSet(void) { memset(s_looseOf, -1, sizeof s_looseOf); s_looseNow = 0; memset(s_looseMask, 0xFF, sizeof s_looseMask); for (int i = 0, e = count(GP_INST); i < e; ++i) if (s_in[i].pad[0] == 2) { const int id = s_in[i].pad[1] | s_in[i].pad[2] << 8; if (id < 4096) s_looseOf[id] = i; } }
void gfxLooseBack(void) { while (s_looseNow) { const LooseWas &w = s_looseWas[--s_looseNow]; memcpy((void *)&s_in[w.at], &w.in, sizeof w.in); } }
void gfxLoose(int id, const float (*m)[4], bool rest)
{
    if (!s_small || id < 0 || id >= 4096 || s_looseOf[id] < 0) return; const int at = s_looseOf[id]; GpInst &in = *(GpInst *)&s_in[at];
    if (in.pad[0] == 2)
    {
        if (s_looseNow == s_looseRoom) { void *p = realloc(s_looseWas, (s_looseRoom + 32) * sizeof *s_looseWas); if (!p) return; s_looseWas = (LooseWas *)p; s_looseRoom += 32; } s_looseWas[s_looseNow] = { at, in }; in.pad[0] = 3; in.mask = LOOSE_MASK + (s_looseNow < 511 ? s_looseNow : 511); ++s_looseNow; // the last one: in all rooms
    }
    if (!m) { in.cull = 0.001f; return; } in.cull = 0; memcpy(in.m, m, 48); const GpShape &sh = s_sh[in.shape]; const float big = sh.scale * 32000; for (int r = 0; r < 3; ++r) { const float mid = in.m[r][3] + dot3(in.m[r], sh.org), half = (fabsf(m[r][0]) + fabsf(m[r][1]) + fabsf(m[r][2])) * big; in.lo[r] = mid - half; in.hi[r] = mid + half; }
    if (const int k = in.mask - LOOSE_MASK; k < 511) { uint64_t c[2] = {}; GpMask &q = s_looseMask[k]; if (boxCells(in.lo, in.hi, c, 400) && (c[0] | c[1])) q.b[0] = c[0], q.b[1] = c[1]; else q.b[0] = q.b[1] = ~0ull; }
    static unsigned turn; if (!rest && (++turn & 7)) return; const float p[3] = { m[0][3], m[1][3], m[2][3] }; static Own o; lightAt(p, o); // its light: now and then on the way, and where it comes to rest; the lamp's is taken into the six sides
    for (int s = 0; s < 6; ++s) { const float d = o.ldir[s / 2] * (s & 1 ? -1 : 1); for (int k = 0; k < 3; ++k) { const float x = sqrtf(o.cube[s][k] * o.cube[s][k] + (d > 0 ? d * o.lcol[k] * (8 / 31.875f) : 0)); in.cube[s][k] = (uint8_t)(fminf(1, x) * 255); } } in.light = 0;
}
float gfxRadius(int shape) { return s_small && shape >= 0 && shape < count(GP_SHAPE) ? s_sh[shape].radius : 0; }
