// The glow around bright places (included by gfx.cpp): RB_ProcessBloom...LDR of the original with the vision file's own numbers, at an eighth of the picture's size. Off: g_gfxSet.glow.
enum { GLOW_AW = 256, GLOW_AH = 136, GLOW_W = 128, GLOW_H = 68 }; static Block s_glowB; static SceGxmRenderTarget *s_glowRt[2]; static SceGxmColorSurface s_glowS[5]; static SceGxmTexture s_glowT[5]; static SceGxmFragmentProgram *s_glowF[5], *s_lookbF, *s_copybF, *s_softF[2]; static const SceGxmProgram *s_glowP[5]; static bool s_glowOk;
static bool glowOpen(Shader *flat)
{
    s_glowB = block("glow", VIDEO, 3 * GLOW_AW * GLOW_AH * 4 + 2 * GLOW_W * GLOW_H * 4); if (!s_glowB.p) return false; uint8_t *p = (uint8_t *)s_glowB.p; const int w[5] = { GLOW_AW, GLOW_W, GLOW_W, GLOW_AW, GLOW_AW }, h[5] = { GLOW_AH, GLOW_H, GLOW_H, GLOW_AH, GLOW_AH }; // the last two: the whole picture out of focus
    for (int i = 0; i < 5; ++i) { sceGxmColorSurfaceInit(&s_glowS[i], SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, w[i], h[i], w[i], p); sceGxmTextureInitLinear(&s_glowT[i], p, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, w[i], h[i], 1); sceGxmTextureSetUAddrMode(&s_glowT[i], SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(&s_glowT[i], SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetMinFilter(&s_glowT[i], SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&s_glowT[i], SCE_GXM_TEXTURE_FILTER_LINEAR); p += w[i] * h[i] * 4; }
    for (int i = 0; i < 2; ++i) { SceGxmRenderTargetParams r = {}; r.width = w[i]; r.height = h[i]; r.scenesPerFrame = i ? 4 : 8; r.multisampleMode = SCE_GXM_MULTISAMPLE_NONE; r.driverMemBlock = (SceUID)-1; const int e = sceGxmCreateRenderTarget(&r, &s_glowRt[i]); if (e < 0) return fail("glow", e); }
    static const char *N[] = { "glow1_f", "glow2_f", "glow3_f", "glow4_f", "blur_f", "lookb_f", "copyb_f", "soft_f", "softb_f" }; for (int i = 0; i < 9; ++i) { Shader *s = shader(N[i]); SceGxmFragmentProgram *f = s ? make(s, i > 6 ? 2 : 0, flat->p) : nullptr; if (!f) return false; if (i < 5) s_glowF[i] = f, s_glowP[i] = s->p; else (i == 5 ? s_lookbF : i == 6 ? s_copybF : s_softF[i - 7]) = f; } return true;
}
static float *s_glowU; static const SceGxmProgram *s_glowNow; static void put4(const char *n, const float *v, int c = 4) { const int k = index(s_glowNow, n); if (k >= 0) memcpy(s_glowU + k, v, c * 4); }
static void glowPass(int program, int target, const SceGxmTexture *from, const Vert2 *screen)
{
    sceGxmBeginScene(C, 0, s_glowRt[target == 1 || target == 2], nullptr, nullptr, nullptr, &s_glowS[target], &s_noDepth); sceGxmSetFrontDepthFunc(C, SCE_GXM_DEPTH_FUNC_ALWAYS); sceGxmSetFrontDepthWriteEnable(C, SCE_GXM_DEPTH_WRITE_DISABLED); sceGxmSetFrontDepthBias(C, 0, 0); sceGxmSetCullMode(C, SCE_GXM_CULL_NONE); sceGxmSetVertexProgram(C, s_flatV); void *u; sceGxmReserveVertexDefaultUniformBuffer(C, &u); float *to = (float *)u + s_flatTo; to[0] = 2.0f / SW; to[1] = -2.0f / SH; to[2] = -1; to[3] = 1;
    sceGxmSetFragmentProgram(C, s_glowF[program]); sceGxmSetFragmentTexture(C, 0, from); sceGxmReserveFragmentDefaultUniformBuffer(C, &u); s_glowU = (float *)u; s_glowNow = s_glowP[program]; (void)screen;
}
static void glowDone(const Vert2 *q) { flatDraw(q, QUADS - 1, 1); sceGxmEndScene(C, nullptr, nullptr); }
static bool glow(const GfxView *v, const Vert2 *q) // after the map's scene; true: s_glowT[2] holds the square root of what is added
{
    const int n = count(GP_LOOK); if (!s_glowOk || !g_gfxSet.glow || !n) return false; const float *b = s_look[v->look >= 0 && v->look < n ? v->look : 0].bloom; auto top = [](float x) { x *= 4; return x < 0.000030517578f ? 0.000030517578f : x > 32 ? 32.0f : x; }; if (b[4] + b[5] + b[6] + b[8] + b[9] + b[10] == 0) return false;
    const float x1 = 1.0f / s_rtW, y1 = 1.0f / s_rtH, d1[4] = { -x1, -y1, x1, y1 }; glowPass(0, 0, &s_sceneT, q); put4("d", d1); glowDone(q);
    const float d2[4] = { -2.0f / 240, -2.0f / GLOW_AH, 2.0f / 240, 2.0f / GLOW_AH }, lo = b[7] * 4 > 32 ? 32 : b[7] * 4, h0 = b[11] * 4 > 32 ? 32 : b[11] * 4, hi = lo < h0 ? h0 : lo + 0.000030517578f, k = 1 / ((hi - lo) / 32); float c6[4] = { k, -(lo / 32) * k, 0.25f, 0.5f }, c7[4], c8[4], c9[4], c10[4], c11[4], c20[4], c21[4];
    for (int i = 0; i < 4; ++i) { const float p = top(b[12 + i]) / 32, r = 1 - p > 1e-6f ? 1 - p : 1e-6f; c7[i] = 1 / p; c8[i] = 1 / r; c9[i] = -p / r; c10[i] = 1 / (b[16 + i] != 0 ? b[16 + i] : 0.1f); c11[i] = 1 / (b[20 + i] != 0 ? b[20 + i] : 0.1f); c20[i] = p; c21[i] = r; }
    glowPass(1, 1, &s_glowT[0], q); put4("d", d2); put4("c5", b); put4("c6", c6); put4("c7", c7); put4("c8", c8); put4("c9", c9); put4("c10", c10); put4("c11", c11); put4("c20", c20); put4("c21", c21); glowDone(q);
    const float sigma = b[32] > 3 ? 3 : b[32] < 1 ? 1 : b[32]; float w[8], t = 0, at[4], we[4]; for (int i = 0; i < 8; ++i) { const float x = i + 0.5f; w[i] = expf(-(x * x) / (2 * sigma * sigma)); t += 2 * w[i]; } for (int i = 0; i < 4; ++i) { we[i] = (w[2 * i] + w[2 * i + 1]) / t; at[i] = w[2 * i + 1] / (w[2 * i] + w[2 * i + 1]) + 2 * i + 0.5f; } // the original's vertex program adds the half point
    const float one[3] = { 1, 1, 1 }, no[3] = {}, dx[2] = { 1.0f / 120, 0 }, dy[2] = { 0, 1.0f / GLOW_H }; glowPass(2, 2, &s_glowT[1], q); put4("at", at); put4("w", we); put4("dir", dx, 2); put4("scale", one, 3); put4("tint", no, 3); glowDone(q); glowPass(2, 1, &s_glowT[2], q); put4("at", at); put4("w", we); put4("dir", dy, 2); put4("scale", b + 4, 3); put4("tint", b + 8, 3); glowDone(q);
    const float X = 1.0f / 120, Y = 1.0f / GLOW_H, s1[4] = { 1.5f * X, 0.5f * Y, 0.5f * X, -1.5f * Y }, s2[4] = { -1.5f * X, -0.5f * Y, -0.5f * X, 1.5f * Y }; glowPass(3, 2, &s_glowT[1], q); put4("d", s1); put4("e", s2); glowDone(q); return true;
}
// The whole picture out of focus (a script's setblur, a failed mission), as RB_BlurScreen: how wide is told in lines of 480; what is narrower than 1440 / lines is laid over the sharp picture by that much. Worked out at a quarter of the size, wide ones in two rounds.
static void softPass(int target, const SceGxmTexture *from, float wide, bool down, const Vert2 *q)
{
    glowPass(4, target, from, q); const float step = 0.55f, p[4] = { down ? 0 : wide * step / 847, down ? wide * step / 480 : 0, 0, 0 }; float w[4], all = 0; for (int i = 0; i < 4; ++i) { const float x = (i + 0.5f) * step; w[i] = expf(-0.5f * x * x); all += 2 * w[i]; } for (float &x : w) x /= all;
    sceGxmSetUniformDataF(s_glowU, sceGxmProgramFindParameterByName(s_glowNow, "p"), 0, 4, p); sceGxmSetUniformDataF(s_glowU, sceGxmProgramFindParameterByName(s_glowNow, "w"), 0, 4, w); glowDone(q);
}
static float soft(const GfxView *v, const Vert2 *q, bool shine) // after glow(); how much of it is seen, it is in s_glowT[4]
{
    if (v->blur <= 0.01f || !s_glowOk) return 0; const float least = 1440.0f / SH, wide = v->blur > least ? v->blur : least;
    if (!shine) { const float x1 = 1.0f / s_rtW, y1 = 1.0f / s_rtH, d1[4] = { -x1, -y1, x1, y1 }; glowPass(0, 0, &s_sceneT, q); put4("d", d1); glowDone(q); }
    const bool two = wide > 7; softPass(3, &s_glowT[0], two ? wide * 0.5f : wide, false, q); softPass(4, &s_glowT[3], two ? wide * 0.5f : wide, true, q); if (two) softPass(3, &s_glowT[4], wide * 0.866f, false, q), softPass(4, &s_glowT[3], wide * 0.866f, true, q); return v->blur < least ? v->blur / least : 1;
}
