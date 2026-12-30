// Still models that stand there many times (README, "Fewer calls"): each different part goes to the chip once, beside it the places and the light of all its copies in sight. On the real Vita a call costs the processor
// 14 us however small the thing is, and far away a mission shows a thousand things of a few dozen kinds. Part of gfx.cpp.
struct Copy { float m[3][4]; uint8_t cube[6][4]; float ldir[3], lcol[3]; }; static_assert(sizeof(Copy) == 96, "a copy");
enum { COPIES = 1536, LOTS = 512 }; struct Lot { int key, n, at, fill, flash; }; static Lot s_lot[LOTS]; static int s_lots, s_copyFrom; static uint16_t *s_lotOf; static int s_lotKeys; static Block s_copy; bool g_gfxSame = true;
struct Wait { uint16_t inst, lot; }; static Wait s_wait[COPIES]; static int s_waits;
static void sameSet(void) { free(s_lotOf); s_lotKeys = count(GP_SHAPE) * 4; s_lotOf = (uint16_t *)calloc(s_lotKeys + 1, 2); s_lots = s_waits = 0; if (!s_copy.p) s_copy = block("copies", MAIN, COPIES * BUFFERS * sizeof(Copy)); }
static bool sameTake(int inst, int shape, int level) // does it go with others? The parts that need a program of their own are not drawn here
{
    if (!g_gfxSame || !s_copy.p || !s_lotOf || s_copyFrom + s_waits >= COPIES) return false; const int key = shape * 4 + level; int l = s_lotOf[key]; if (!l) { if (s_lots == LOTS) return false; s_lot[s_lots] = { key, 0, 0, 0, 0 }; s_lotOf[key] = l = ++s_lots; }
    ++s_lot[l - 1].n; if (s_flashes && !s_lot[l - 1].flash) s_lot[l - 1].flash = flashAt(s_in[inst].lo, s_in[inst].hi, s_flash); /* one for all copies: where it does not reach it adds nothing */ s_wait[s_waits++] = { (uint16_t)inst, (uint16_t)(l - 1) }; return true;
}
static void sameDraw(void)
{
    static struct { uint16_t mat, lot; int part; } job[2048]; int jobs = 0, at = s_copyFrom; Copy *const base = (Copy *)s_copy.p + COPIES * (s_frame % BUFFERS);
    for (int i = 0; i < s_lots; ++i) { Lot &q = s_lot[i]; s_lotOf[q.key] = 0; q.at = q.fill = at; at += q.n; const GpShape &sh = s_sh[q.key >> 2]; const int l = q.key & 3; for (int k = 0; k < sh.parts[l]; ++k) { const int p = sh.part[l] + k; const uint16_t m = s_part[p].mat; if (s_mat[m].many && jobs < 2048) job[jobs++] = { m, (uint16_t)i, p }; } }
    for (int i = 0; i < s_waits; ++i)
    {
        const GpInst &in = s_in[s_wait[i].inst]; const GpShape &sh = s_sh[in.shape]; Copy c; for (int r = 0; r < 3; ++r) { for (int k = 0; k < 3; ++k) c.m[r][k] = in.m[r][k] * sh.scale; c.m[r][3] = in.m[r][3] + dot3(in.m[r], sh.org); }
        memcpy(c.cube, in.cube, sizeof c.cube); const float *l = in.light ? s_lamp[in.light - 1] : nullptr, *to = in.ldir; if (in.light && in.light == s_sunLamp) l = s_sun, to = s_sunDir; for (int k = 0; k < 3; ++k) c.ldir[k] = to[k], c.lcol[k] = l ? l[k] * in.lpow / 8 : 0; memcpy(&base[s_lot[s_wait[i].lot].fill++], &c, sizeof c);
    }
    std::sort(job, job + jobs, [](const auto &a, const auto &b) { return a.mat != b.mat ? a.mat < b.mat : a.part < b.part; });
    for (int i = 0; i < jobs; ++i)
    {
        const Mat &m = s_mat[job[i].mat]; const GpPart &p = s_part[job[i].part]; const Lot &q = s_lot[job[i].lot]; int fl = q.flash ? flashFor(m, q.flash) : 0; if (fl && !m.gmany[fl > 15]) fl = 0; const FProg *const f = fl ? m.gmany[fl > 15] : m.many; setMat(m, f); const VProg *v = f->v; if (S.v != v || S.uv != m.uv || S.own != &s_copy || S.flashV != fl) { if (S.v != v) sceGxmSetVertexProgram(C, v->v); S.v = v; S.own = &s_copy; float *u = uniforms(v, m.uv); if (fl) flashPut(u, v, fl, s_flash); else S.flashV = 0; }
        stream(s_sv + p.base); sceGxmSetVertexStream(C, 1, base + q.at); sceGxmDrawInstanced(C, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, s_si + p.index, p.count * q.n, p.count); ++g_gfxStats.draws; g_gfxStats.tris += p.count / 3 * q.n;
    }
    s_copyFrom = at; s_lots = s_waits = 0;
}
