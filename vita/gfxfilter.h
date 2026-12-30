// What the scripts of a mission lay over the whole picture (included by gfx.cpp): the engine's generic filters (cg->genericFilterPass..., RB_GenericFilter), each worked out from the PC's own shader; the last step of the picture, under the display.
// The film frames of the Pentagon's (GF_OPEN, GF_CAM1, GF_CAM2) are plain rectangles, those that bend the picture have programs (shaders/flat.cg, FILT), a pilot's helmet adds the room in its visor, and a lens flare is up to 82 small pictures that follow the sun.
static SceGxmFragmentProgram *s_filtF[4][2], *s_helmF, *s_openF; static bool s_filtOk, s_filtBad;
static bool filterOpen(void)
{
    if (s_filtOk || s_filtBad) return s_filtOk; s_filtBad = true; static const char *const N[4][2] = { { "haz_f", "hazb_f" }, { "ice_f", "iceb_f" }, { "bino_f", "binob_f" }, { "bulge_f", "bulgeb_f" } }; const SceGxmProgram *v = shader("flat_v")->p; auto one = [&](const char *n, int blend) -> SceGxmFragmentProgram * { Shader *s = shader(n); return s ? make(s, blend, v) : nullptr; };
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 2; ++k) if (!(s_filtF[i][k] = one(N[i][k], 0))) return false; s_helmF = one("helm_f", GP_ADD); s_openF = one("open_f", GP_BLEND); if (!s_picF[GP_ADD]) s_picF[GP_ADD] = one("pic_f", GP_ADD); s_filtBad = !s_helmF || !s_openF || !s_picF[GP_ADD]; return s_filtOk = !s_filtBad;
}
static void filterPut(const char *prog, const char *name, const float *v, int n) { static void *b; static const char *of; if (!name) { of = prog; sceGxmReserveFragmentDefaultUniformBuffer(C, &b); return; } if (const SceGxmProgramParameter *q = sceGxmProgramFindParameterByName(shader(of)->p, name)) sceGxmSetUniformDataF(b, q, 0, n, v); }
static int s_filtQuad; // the next free one of those at the end
static int filterQuad(Vert2 *q, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t c = ~0u) { if (s_filtQuad >= QUADS - 2) return QUADS - 3; Vert2 *f = q + 4 * s_filtQuad; f[0] = { x0 * SW, y0 * SH, u0, v0, c }; f[1] = { x1 * SW, y0 * SH, u1, v0, c }; f[2] = { x1 * SW, y1 * SH, u1, v1, c }; f[3] = { x0 * SW, y1 * SH, u0, v1, c }; return s_filtQuad++; }
static void sceneState(bool shine) { sceGxmSetFragmentProgram(C, shine ? g_gfxSet.look ? s_lookbF : s_copybF : g_gfxSet.look ? s_lookF : s_copyF); if (shine) sceGxmSetFragmentTexture(C, 2, &s_glowT[2]); sceGxmSetFragmentTexture(C, 0, &s_sceneT); sceGxmSetFragmentTexture(C, 1, &s_lutT[s_lutAt]); }
static SceGxmTexture *filterArt(const GfxView *v, int which = 0) { return v->filter.mat >= 0 && v->filter.mat < s_flats ? flatTexture(v->filter.mat, which) : nullptr; }
static bool filterScene(const GfxView *v, Vert2 *q, bool shine) // in place of the plain picture; false: nothing of the kind
{
    const GfxFilter &F = v->filter; if (F.kind < GF_CAM1 || !filterOpen()) return false; const float a = F.p[0] < 0 ? 0 : F.p[0] > 1 ? 1 : F.p[0];
    if (F.kind == GF_CAM1 || F.kind == GF_CAM2) // the picture shrinks into a part of the screen, films run in the others
    {
        const int black = filterQuad(q, 0, 0, 1, 1, 0, 0, 0, 0, 0xFF000000); sceGxmSetFragmentProgram(C, s_boxF); flatDraw(q, black, 1); const bool one = F.kind == GF_CAM1;
        if (g_levelFilm) for (int i = 1; i < 3; ++i) if (F.p[i] >= 0.5f) { const float x = one && i == 1 ? 0 : 0.5f, y = one || i == 2 ? 0.5f : 0; const int k = one ? filterQuad(q, x, y, x + 0.5f, 1, x, 0, x + 0.5f, 1) : filterQuad(q, x, y, 1, y + 0.5f, 0, y, 1, y + 0.5f); sceGxmSetFragmentProgram(C, s_picF[GP_OPAQUE] ? s_picF[GP_OPAQUE] : s_picF[GP_BLEND]); sceGxmSetFragmentTexture(C, 0, g_levelFilm); flatDraw(q, k, 1); }
        const int k = one ? filterQuad(q, 0.25f * a, 0, 1 - 0.25f * a, 1 - 0.5f * a, 0, 0, 1, 1) : filterQuad(q, 0, 0.25f * a, 1 - 0.5f * a, 1 - 0.25f * a, 0, 0, 1, 1); sceneState(shine); flatDraw(q, k, 1); return true;
    }
    static const char *const N[4][2] = { { "haz_f", "hazb_f" }, { "ice_f", "iceb_f" }, { "bino_f", "binob_f" }, { "bulge_f", "bulgeb_f" } }; const int i = F.kind - GF_MASK; if (i < 0 || i > 3) return false; const SceGxmTexture *t = filterArt(v), *t2 = i == 2 ? filterArt(v, 1) : t; if (!t || !t2) return false;
    float p[4] = { F.p[0], 0, 0, 0 }; if (i == 0) p[0] = -0.05f * F.p[0]; if (i == 3) { const float x = F.p[0] - truncf(F.p[0]); p[0] = fabsf(sinf(3.14159f * powf(fmaxf(0, x), 0.75f))); p[1] = fabsf(sinf(3.14159f * powf(fmaxf(0, x), 0.15f))); }
    sceGxmSetFragmentProgram(C, s_filtF[i][shine]); sceGxmSetFragmentTexture(C, 0, &s_sceneT); sceGxmSetFragmentTexture(C, 1, &s_lutT[s_lutAt]); if (shine) sceGxmSetFragmentTexture(C, 2, &s_glowT[2]); sceGxmSetFragmentTexture(C, 3, t); if (i == 2) sceGxmSetFragmentTexture(C, 4, t2); filterPut(N[i][shine], nullptr, nullptr, 0); filterPut(nullptr, "p", p, 4); flatDraw(q, QUADS - 1, 1); return true;
}
// The lens flare, as the PC's vertex program sw4_2d_superflare makes it: 20 rings that hang on the way from the sun through the middle, glows, streaks, 10 + 3 + 40 small ones; what differs between them comes from a number that depends only on which one it is.
static int flareQuads(const GfxView *v, const GfxFlare &f, Vert2 *q, int &first)
{
    const float d[3] = { f.at[0] - v->eye[0], f.at[1] - v->eye[1], f.at[2] - v->eye[2] }, w = d[0] * v->fwd[0] + d[1] * v->fwd[1] + d[2] * v->fwd[2]; first = s_filtQuad; if (w <= 0 || f.strength <= 0.002f) return 0;
    const float X = 0.5f - 0.5f * (d[0] * v->left[0] + d[1] * v->left[1] + d[2] * v->left[2]) / (w * v->tanX), Y = 0.5f + 0.5f * (d[0] * v->up[0] + d[1] * v->up[1] + d[2] * v->up[2]) / (w * v->tanY); if (X < 0 || X > 1 || Y < 0 || Y > 1) return 0;
    const float u2 = 2 * X - 1, v2 = 2 * Y - 1, D = sqrtf(u2 * u2 + v2 * v2) * (SH / (float)SW), ex = fmaxf(0, fabsf(u2) - 0.95f), ey = fmaxf(0, fabsf(v2) - 0.95f), edge = 1 - fminf(1, sqrtf(ex * ex + ey * ey) * 20), all = edge * 2 * f.strength; if (all <= 0) return 0; auto mix = [](float t, float a, float b) { return t * a + (1 - t) * b; };
    struct One { float a, b, cx, cy, cz, cw, y; }; static One R[82]; static bool made; if (!made) // the numbers of chance: the same in every picture
    {
        made = true; auto h = [](const float *r) { const float x = r[0] * 81.2395f + r[1] * 17.348f + r[2] * 37.3498f + r[3] * 59.3948f; return x - floorf(x); };
        for (int i = 0; i < 82; ++i) { float r[4] = { i + 33.147f, i + 1.543f, i + 74.35f, i + 87.34f }; for (int k = 0; k < 6; ++k) r[k & 3] = h(r); const float z = h(r); float r2[4] = { r[0], r[1], z, r[3] }; const float y = h(r2); float s[4] = { i + 0.345f, i + 9.35f, i + 1.345f, i + 12.04f }; for (int k = 0; k < 4; ++k) s[k] = h(s); R[i] = { y * 2 - 1, h(s), r[0], r[1], z, r[3], 0 }; }
    }
    const int many = f.quads < 82 ? f.quads : 82; for (int i = 0; i < many; ++i)
    {
        const One &r = R[i]; float px = X, py = Y, sx = 1, sy = 1, turn = 0, c[3], ux = 0.25f, uy = 0.25f, us = 0.25f, vs = 0.25f; auto along = [&](float t) { px = mix(t, X, 1 - X); py = mix(t, Y, 1 - Y); };
        if (i < 20) { const float t = i * 0.0526316f + r.a * 0.005f; along(t * 2 - 1); sx = sy = fminf(0.51f, fmaxf(0.4f, fabsf(t * 2 - 1.5f))); c[0] = c[1] = c[2] = 0.015f; }
        else if (i == 20) { c[0] = D * D * 0.0392857f; c[1] = D * D * 0.0503247f; c[2] = D * D * 0.1f; px = 1 - X; py = 1 - Y; ux = 0.25f; uy = 0.75f; turn = 360; }
        else if (i < 24) { const float t = r.cz * 0.6f; sx = sy = (r.cy * 0.3f + 0.4f) * fmaxf(0.1f, fabsf(r.cz * 0.6f - 0.5f)); const float k = D * 0.98f; c[0] = (1 - 0.607143f * r.b) * k; c[1] = (0.668831f - 0.165584f * r.b) * k; c[2] = (0.392857f + 0.607143f * r.b) * k; along(t); uy = 0; turn = r.cx * 360; }
        else if (i == 24) { c[0] = 0.107143f; c[1] = 0.0923585f; c[2] = 0.0420917f; ux = 0; sx = sy = 1.5f; turn = r.cx * 360; }
        else if (i == 25) { along(-0.5f); c[0] = 0.13875f; c[1] = 0.163977f; c[2] = 0.2775f; ux = 0; uy = 0.5f; us = 1; vs = 0.25f; sx = 1; sy = 0.668831f; turn = -45; }
        else if (i == 26) { c[0] = 0.188304f; c[1] = 0.220739f; c[2] = 0.2775f; ux = 0; uy = 0.5f; us = 1; vs = 0.25f; sx = 2; sy = 0.5f; turn = -45; }
        else if (i == 27) { const float k = D * 0.5f + 0.5f; c[0] = k * 0.437143f; c[1] = k * 0.359081f; c[2] = k * 0.265408f; sx = sy = (1.5f - 0.5f * D) * 0.4f; ux = 0.5f; uy = 0; us = vs = 0.5f; }
        else if (i == 28) { sx = sy = (4 - 3 * powf(D, 0.25f)) * 1.5f; px = 2 - 3 * X; py = 2 - 3 * Y; c[0] = 0.15f; c[1] = 0.177273f; c[2] = 0.2f; }
        else if (i < 39) { along(r.cz * 2 - 1); sx = sy = r.cy * 0.02f + 0.02f; c[0] = (0.833604f + 0.049513f * r.b) * 0.3f; c[1] = (0.928571f + 0.071429f * r.b) * 0.3f; c[2] = (0.696429f + 0.017857f * r.b) * 0.3f; ux = uy = 0; }
        else if (i < 42) { along(((i - 39) * 0.5f + r.a * 0.0333333f) * 0.25f + 0.5f); sx = sy = (r.cy * 0.6f + 0.4f) * (powf(D, 2.3432f) * 0.75f + 0.25f); c[0] = (0.325255f + 0.674745f * r.b) * 0.1f; c[1] = (0.392219f + 0.028236f * r.b) * 0.1f; c[2] = (0.535714f - 0.285714f * r.b) * 0.1f; ux = uy = 0; }
        else { const float t = (i - 42) * 0.025641f + r.a * 0.00625f; along(t * 1.5f - 0.5f); sx = sy = (r.cy * 0.25f + 0.05f) * fmaxf(0.1f, fabsf(t * 1.5f - 1)); c[0] = (1 - 0.571429f * r.b) * 0.00277778f; c[1] = (0.696429f - 0.137987f * r.b) * 0.00277778f; c[2] = (0.392857f + 0.607143f * r.b) * 0.00277778f; uy = 0; turn = r.cx * 360; }
        uint32_t col = 0xFF000000; for (int k = 0; k < 3; ++k) { const float x = c[k] * all * 255 + 0.5f; col |= (uint32_t)(x > 255 ? 255 : x < 0 ? 0 : x) << 8 * k; } if (!(col & 0xFFFFFF) || s_filtQuad >= QUADS - 3) continue;
        const float an = (turn + 45) * 0.0174533f, co = cosf(an), si = sinf(an); Vert2 *o = q + 4 * s_filtQuad++; static const float K[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } }; for (int k = 0; k < 4; ++k) { const float a = (2 * K[k][0] - 1) * sx, b = (2 * K[k][1] - 1) * sy, x = px * 2 - 1 + a * co + b * si, y = py * 2 - 1 + b * co - a * si; o[k] = { (x * 0.5f + 0.5f) * SW, (0.5f - y * 0.5f) * SH, K[k][0] * us + ux, K[k][1] * vs + uy, col }; }
    }
    return s_filtQuad - first;
}
static bool s_flareNow; static void flares(const GfxView *v, Vert2 *q) // into a small picture of their own, before the last step
{
    s_flareNow = false; if (!s_glowOk || !g_gfxSet.glow || (v->flare[0].strength <= 0 && v->flare[1].strength <= 0)) return; static int mat = -2; if (mat == -2 && s_flats) mat = gfxFlat("generic_filter_superflare"); if (mat < 0 || !filterOpen()) return; SceGxmTexture *t = flatTexture(mat); if (!t) return;
    int a[2], n[2]; for (int i = 0; i < 2; ++i) n[i] = v->flare[i].strength > 0 ? flareQuads(v, v->flare[i], q, a[i]) : 0; if (!n[0] && !n[1]) return; const int black = filterQuad(q, 0, 0, 1, 1, 0, 0, 0, 0, 0xFF000000);
    sceGxmBeginScene(C, 0, s_glowRt[0], nullptr, nullptr, nullptr, &s_glowS[3], &s_noDepth); flatState(SW, SH); sceGxmSetFragmentProgram(C, s_boxF); flatDraw(q, black, 1); sceGxmSetFragmentProgram(C, s_picF[GP_ADD]); sceGxmSetFragmentTexture(C, 0, t); for (int i = 0; i < 2; ++i) if (n[i]) flatDraw(q, a[i], n[i]); sceGxmEndScene(C, nullptr, nullptr); s_flareNow = true;
}
static void filterLast(const GfxView *v, Vert2 *q) // over the finished picture: the flare, a film that opens, the helmet's visor, the frame of a mask
{
    const GfxFilter &F = v->filter; if (s_flareNow) { sceGxmSetFragmentProgram(C, s_picF[GP_ADD]); sceGxmSetFragmentTexture(C, 0, &s_glowT[3]); flatDraw(q, QUADS - 1, 1); }
    if (F.kind == GF_OPEN && g_levelFilm && filterOpen()) if (const SceGxmTexture *t = filterArt(v)) { const float a = F.p[0] < 0 ? 0 : F.p[0] > 1 ? 1 : F.p[0], e = powf(a, 0.6f), x = 0.54f * (1 - e), y = 0.25f * (1 - e); if (a > 0) { const int k = filterQuad(q, x, y, x + e, y + e, 0, 0, 1, 1); const float p[4] = { a }; sceGxmSetFragmentProgram(C, s_openF); sceGxmSetFragmentTexture(C, 0, g_levelFilm); sceGxmSetFragmentTexture(C, 1, t); filterPut("open_f", nullptr, nullptr, 0); filterPut(nullptr, "p", p, 4); flatDraw(q, k, 1); } }
    if (F.kind == GF_HELMET && filterOpen()) { const SceGxmTexture *a = filterArt(v), *b = filterArt(v, 1); if (a && b) { const float r[3] = { -v->left[0], -v->left[1], -v->left[2] }; sceGxmSetFragmentProgram(C, s_helmF); sceGxmSetFragmentTexture(C, 0, a); sceGxmSetFragmentTexture(C, 1, b); filterPut("helm_f", nullptr, nullptr, 0); filterPut(nullptr, "l", v->fwd, 3); filterPut(nullptr, "u", v->up, 3); filterPut(nullptr, "s", r, 3); flatDraw(q, QUADS - 1, 1); } }
    if (F.over >= 0 && F.over < s_flats) if (const SceGxmTexture *t = flatTexture(F.over)) { const float a = F.overBy < 0 ? 0 : F.overBy > 1 ? 1 : F.overBy; const int k = filterQuad(q, 0, 0, 1, 1, 0, 0, 1, 1, (uint32_t)(a * 255) << 24 | 0xFFFFFF); sceGxmSetFragmentTexture(C, 0, t); sceGxmSetFragmentProgram(C, s_picF[s_flatMat[F.over].blend]); flatDraw(q, k, 1); }
}
