// The light that shots, explosions, power-ups, perk machines throw on what is around them (README, "Light from effects"). As the PC: effects ask for it (fx.cpp), of all that are in sight the four that look largest from
// here count (r_dlightLimit), and only walls and models they reach get the programs with one or two more lights. The PC adds up to three to one surface, here it is the two that give the most there. Part of gfx.cpp.
#include "fxdraw.h"
enum { FLASHES = 4 }; struct Flash { float p[3], r, c[3]; }; static Flash s_flash[FLASHES], s_flashHere[FLASHES]; /* the second: in the space of the wall that is being drawn */ static int s_flashes, s_flashIns; static FxLight s_flashIn[FX_LIGHTS];
static bool around(const float *lo, const float *hi, bool exact);
static void flashTake(const FxFrame *f) { s_flashIns = f && g_gfxSet.flashes ? f->lights : 0; if (s_flashIns) memcpy(s_flashIn, f->light, s_flashIns * sizeof(FxLight)); } // for the next picture: this one's walls are drawn before its effects are ready
static void flashSet(void)
{
    s_flashes = 0; float worth[FLASHES]; for (int i = 0; i < s_flashIns; ++i)
    {
        const FxLight &l = s_flashIn[i]; if (l.r <= 0 || l.c[0] + l.c[1] + l.c[2] < 0.002f) continue; float lo[3], hi[3], d = 0; for (int k = 0; k < 3; ++k) { lo[k] = l.p[k] - l.r; hi[k] = l.p[k] + l.r; const float x = l.p[k] - V->eye[k]; d += x * x; } if (!around(lo, hi, false)) continue;
        const float w = l.r * l.r / fmaxf(d, 1); int at = s_flashes < FLASHES ? s_flashes++ : FLASHES; if (at == FLASHES) { if (w <= worth[FLASHES - 1]) continue; at = FLASHES - 1; } for (; at > 0 && worth[at - 1] < w; --at) worth[at] = worth[at - 1], s_flash[at] = s_flash[at - 1]; worth[at] = w; memcpy(s_flash[at].p, l.p, 12); s_flash[at].r = l.r; memcpy(s_flash[at].c, l.c, 12);
    }
    memcpy(s_flashHere, s_flash, sizeof s_flash); g_gfxStats.flashes = s_flashes;
}
static void flashIn(const float (*m)[4]) // a moving wall
{
    for (int i = 0; i < s_flashes; ++i) { const float d[3] = { s_flash[i].p[0] - m[0][3], s_flash[i].p[1] - m[1][3], s_flash[i].p[2] - m[2][3] }; for (int k = 0; k < 3; ++k) s_flashHere[i].p[k] = d[0] * m[0][k] + d[1] * m[1][k] + d[2] * m[2][k]; } S.flashF = S.flashV = 0;
}
static int flashAt(const float *lo, const float *hi, const Flash *F) // 0: none reaches this box, else its number + 1, and + 16 times that of a second one: the two that give the most
{
    int a = 0, b = 0; float wa = 0.002f, wb = 0.002f; for (int i = 0; i < s_flashes; ++i) { const Flash &f = F[i]; float d = 0; for (int k = 0; k < 3; ++k) { const float x = f.p[k] < lo[k] ? lo[k] - f.p[k] : f.p[k] > hi[k] ? f.p[k] - hi[k] : 0; d += x * x; } const float w = (1 - d / (f.r * f.r)) * (f.c[0] + f.c[1] + f.c[2]); if (w > wa) wb = wa, b = a, wa = w, a = i + 1; else if (w > wb) wb = w, b = i + 1; } return a < b ? a | b << 4 : b ? b | a << 4 : a;
}
static void flashSet(Mat &o) // are there programs with a light for this material?
{
    o.lit = o.got = 0; if (!o.v || !o.f || o.film || o.over) return; const char *v = o.v->name, *f = o.f->name; if (!o.v->model) { o.lit = f[0] == 'w' && strchr("rbt", f[1]); return; }
    static const char *const V_[] = { "m0", "k0", "k1", "m0e", "k0e", "k1e", "k0c", "k1c", "k0ec", "k1ec" }; bool is = false; for (const char *n : V_) is |= !strcmp(v, n); o.lit = is && f[0] == 'm' && strchr("brta", f[1]) && strcmp(f, "mtv");
}
static int flashFor(const Mat &m, int fl) // fl, if this material has its programs for it; they are made when first wanted (names with x for one light, y for two)
{
    if (!fl || !m.lit) return 0; const int two = fl > 15; if (!(m.got >> two & 1))
    {
        m.got |= 1 << two; const char *v = m.v->name, *f = m.f->name, x = two ? 'y' : 'x', *plus = strchr(v, '+'); char q[24], p[24]; snprintf(q, sizeof q, "%.*s%c%s", plus ? (int)(plus - v) : 11, v, x, plus ? plus : ""); const VProg *V1 = vprog(q); const FProg *F1 = nullptr, *D1 = nullptr, *M1 = nullptr;
        if (V1 && m.v->model) { F1 = fprog(f, m.blend, V1); if (m.many) { const VProg *const V2 = vprog(two ? "m0iy" : "m0ix"); M1 = V2 ? fprog(f, m.blend, V2) : nullptr; } } else if (V1) { snprintf(p, sizeof p, "%.18s%c", f, x); F1 = fprog(p, m.blend, V1); if (m.dark) { snprintf(p, sizeof p, "%.18s%c", m.dark->name, x); if (!(D1 = fprog(p, m.blend, V1))) F1 = nullptr; } }
        m.gv[two] = F1 ? V1 : nullptr; m.gf[two] = F1; m.gd[two] = D1; m.gmany[two] = M1; if (!F1) printf("VITA no light on %s %s: %s\n", v, f, g_gfxError); *g_gfxError = 0;
    }
    return m.gv[two] ? fl : 0;
}
static void flashPut(float *u, const VProg *v, int fl, const Flash *F) // the points' part
{
    for (int i = 0, k = fl; k; ++i, k >>= 4) { const Flash &f = F[(k & 15) - 1]; if (v->at[U_GLOW] >= 0) { float *q = u + v->at[U_GLOW] + 4 * i; memcpy(q, f.p, 12); q[3] = 1 / f.r; } if (v->at[U_GLIM] >= 0) { float *q = u + v->at[U_GLIM] + 4 * i; for (int e = 0; e < 3; ++e) q[e] = f.c[e] / s_eye[3]; q[3] = 0.0001f; } } S.flashV = fl;
}
static void flashDots(const Mat &m, const FProg *f, int fl) // the dots' part, together with the light that changes: they share one room
{
    if (S.flashF == fl && S.lamp == m.lamp) return; void *u; sceGxmReserveFragmentDefaultUniformBuffer(C, &u); float *o = (float *)u; if (f->dyn >= 0) for (int k = 0; k < 4; ++k) o[f->dyn + k] = m.lamp && k < 3 ? m.lamp[k] / 32 : 0;
    if (f->glim >= 0) for (int i = 0, k = fl; k; ++i, k >>= 4) for (int e = 0; e < 4; ++e) o[f->glim + 4 * i + e] = e < 3 ? s_flashHere[(k & 15) - 1].c[e] / (s_eye[3] * 2.1025f) : 0; const Flash &l = s_flashHere[(fl & 15) - 1]; if (f->geye >= 0) for (int k = 0; k < 4; ++k) o[f->geye + k] = k < 3 ? (s_nowEye[k] - l.p[k]) / l.r : 1; S.flashF = fl; S.lamp = m.lamp;
}
