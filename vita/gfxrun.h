// Walls that can go to the chip in one call (README, "Fewer calls"): same picture, same program, side by side in the list of corners. Two that differ in nothing but the lamp that shines on them go together while
// both lamps are equally bright or out; a few triangles between them that nobody sees are drawn along with them: a call costs the processor 14 us, a hundred triangles the chip less than a third of that. Part of gfx.cpp.
enum { GAP = 100 * 3 }; bool g_gfxRuns = true;
static bool black(const float *l) { return l[0] <= 0 && l[1] <= 0 && l[2] <= 0; }
static bool alike(const Mat &a, const Mat &b) { if (a.kin != b.kin) return false; const float *p = a.lamp && a.dark && !black(a.lamp) ? a.lamp : nullptr, *q = b.lamp && b.dark && !black(b.lamp) ? b.lamp : nullptr; return p && q ? !memcmp(p, q, 12) : p == q; }
static bool goesOn(const GpCluster &a, unsigned end, const GpCluster &b) { return b.base == a.base && b.index >= end && b.index - end <= (g_gfxRuns ? GAP : 0) && (a.mat == b.mat || (g_gfxRuns && alike(s_mat[a.mat], s_mat[b.mat]))); }
static const FProg *lampOut(const Mat &m) { return m.dark && m.lamp && black(m.lamp) ? m.dark : nullptr; } // its lamp is out: the program without one
static void kinSet(int i, const GpMat *M, const GpProg *R) // the baker puts kin next to each other
{
    Mat &o = s_mat[i]; o.kin = i; if (!i || o.v->model || o.film || o.screen || o.front || o.over || o.t[0] == &s_camT) return; const Mat &p = s_mat[i - 1]; const GpMat &a = M[i], &b = M[i - 1]; if (p.v->model || p.film || p.screen || p.front || p.over || p.t[0] == &s_camT || memcmp(a.tex, b.tex, sizeof a.tex) || strcmp(R[a.prog].v, R[b.prog].v)) return;
    char f[2][20]; for (int k = 0; k < 2; ++k) { strncpy(f[k], R[(k ? b : a).prog].f, 19); f[k][19] = 0; const int n = strlen(f[k]); if (n > 2 && f[k][n - 1] == 'd') f[k][n - 1] = 0; } if (strcmp(f[0], f[1])) return;
    if (a.blend == b.blend && a.cull == b.cull && a.zwrite == b.zwrite && a.offset == b.offset && a.layers == b.layers && a.lightmap == b.lightmap && a.sort == b.sort && a.gloss == b.gloss && a.edge == b.edge && a.uv == b.uv && a.pad == b.pad) o.kin = p.kin;
}
static void darkSet(Mat &o, const char *f, int blend) { o.dark = nullptr; const int n = strlen(f); if (o.v->model || !o.lamp || n < 3 || n > 19 || f[0] != 'w' || f[n - 1] != 'd') return; char q[20]; memcpy(q, f, n - 1); q[n - 1] = 0; o.dark = fprog(q, blend, o.v); }
