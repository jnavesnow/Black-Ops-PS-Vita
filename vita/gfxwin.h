// Screens in the room that show a menu (the original's "ui3d" picture: windows 0 and 1 of 1024 x 512): each window is a picture of its own, drawn before the room, on the surfaces with the material mtl_ui3d_0, _1. Part of gfx.cpp.
enum { WINS = 2, WIN_W = 640, WIN_H = 480 }; static Block s_winArt; static SceGxmRenderTarget *s_rtWin; static SceGxmColorSurface s_winS[WINS]; SceGxmTexture s_winT[WINS]; static bool s_winOn, s_glassMap;
static int winOf(const char *material) { if (!strncmp(material, "mc/", 3)) material += 3; return !strncmp(material, "mtl_ui3d_", 9) && material[9] >= '0' && material[9] < '0' + WINS ? material[9] - '0' : -1; }
static bool winOpen(void)
{
    if (s_winOn) return true; const unsigned one = WIN_W * WIN_H * 4; s_winArt = block("screens in the room", VIDEO, one * WINS); if (!s_winArt.p) return false; memset(s_winArt.p, 0, one * WINS); SceGxmRenderTargetParams r = {}; r.width = WIN_W; r.height = WIN_H; r.scenesPerFrame = WINS; r.multisampleMode = SCE_GXM_MULTISAMPLE_NONE; r.driverMemBlock = (SceUID)-1; const int e = sceGxmCreateRenderTarget(&r, &s_rtWin); if (e < 0) return fail("screens in the room", e);
    for (int i = 0; i < WINS; ++i) { uint8_t *p = (uint8_t *)s_winArt.p + one * i; sceGxmColorSurfaceInit(&s_winS[i], SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, WIN_W, WIN_H, WIN_W, p); SceGxmTexture &t = s_winT[i]; sceGxmTextureInitLinear(&t, p, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, WIN_W, WIN_H, 1); sceGxmTextureSetMinFilter(&t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&t, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetUAddrMode(&t, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(&t, SCE_GXM_TEXTURE_ADDR_CLAMP); }
    return s_winOn = true;
}
// The page behind an open one: two passes, across into window 1, then down onto the screen; as wide as the original's two filters of 4 points of 480 lines, one after the other.
static SceGxmFragmentProgram *s_blurF; static int s_blurP, s_blurW; static float s_blurOn, s_blurDark;
static void blurSet(const SceGxmTexture *t, bool down)
{
    sceGxmSetFragmentTexture(C, 0, t); sceGxmSetFragmentProgram(C, s_blurF); void *b; sceGxmReserveFragmentDefaultUniformBuffer(C, &b); float *p = (float *)b + s_blurP; const float sigma = 5.657f * fmaxf(0.05f, s_blurOn), step = 0.55f; p[0] = down ? 0 : sigma * step / 853; p[1] = down ? sigma * step / 480 : 0; p[2] = down ? s_blurOn : 0; p[3] = s_blurDark;
    float w[4], all = 0; for (int i = 0; i < 4; ++i) { const float x = (i + 0.5f) * step; w[i] = expf(-0.5f * x * x); all += 2 * w[i]; } for (float &x : w) x /= all; sceGxmSetUniformDataF(b, sceGxmProgramFindParameterByName(shader("blur_f")->p, "w"), 0, 4, w);
}
static void flatRuns(const Vert2 *q, int runs, int win) { for (int i = 0; i < runs; ++i) { if (s_run[i].win != win) continue; const int k = s_run[i].kind; if (k == FLAT + HUD_BLUR) { if (s_blurF && s_winOn) blurSet(&s_winT[1], true), flatDraw(q, s_run[i].first, s_run[i].count); continue; } if (k == FLAT + HUD_FILM) { if (g_levelFilm) sceGxmSetFragmentTexture(C, 0, g_levelFilm), sceGxmSetFragmentProgram(C, s_picF[GP_BLEND]), flatDraw(q, s_run[i].first, s_run[i].count); continue; } SceGxmTexture *t = nullptr; if (k >= FLAT && !(t = flatTexture(k - FLAT))) continue; if (k != BOX) sceGxmSetFragmentTexture(C, 0, k == TEXT ? &s_fontT : t); const GpMat *own = k >= FLAT && s_flatMat[k - FLAT].prog && s_flatMat[k - FLAT].prog != 4 ? &s_flatMat[k - FLAT] : nullptr;
    if (own && own->prog >= 6) // a scope's glass: the scene once more, bent
    {
        const int g = own->prog - 6; SceGxmTexture *u = flatTexture(k - FLAT, 1); if (!u || !s_glassMap) continue; const Vert2 *f = q + 4 * s_run[i].first; sceGxmSetFragmentProgram(C, s_shine ? s_glassF[g] : s_ownF[own->prog]); sceGxmSetFragmentTexture(C, 1, &s_lutT[s_lutAt]); sceGxmSetFragmentTexture(C, 2, &s_sceneT); if (g) sceGxmSetFragmentTexture(C, 3, u); if (s_shine) sceGxmSetFragmentTexture(C, 4, &s_glowT[2]);
        const SceGxmProgram *p = shader(g ? s_shine ? "hotb_f" : "hot_f" : s_shine ? "lensb_f" : "lens_f")->p; void *b; sceGxmReserveFragmentDefaultUniformBuffer(C, &b); static uint32_t r = 7; float a[4] = { f[0].x / SW, f[0].y / SH, (f[2].x - f[0].x) / SW, (f[2].y - f[0].y) / SH }, c[4] = { 10.0f / SH }; for (int j = 1; j < 3; ++j) r = r * 1664525 + 1013904223, c[j] = (r >> 16) / 65536.0f; sceGxmSetUniformDataF(b, sceGxmProgramFindParameterByName(p, "p"), 0, 4, a); sceGxmSetUniformDataF(b, sceGxmProgramFindParameterByName(p, "q"), 0, 4, c);
        flatDraw(q, s_run[i].first, s_run[i].count); continue;
    }
    if (own) // blood, a jammed map, a missile's camera: two pictures and a shader of their own (shaders/flat.cg)
    {
        SceGxmTexture *u = flatTexture(k - FLAT, 1); if (!u) continue; sceGxmSetFragmentTexture(C, 1, u); if (own->prog == 5) { s_camSeen = s_frame; if (!s_camOk) continue; sceGxmSetFragmentTexture(C, 2, &s_camT); } sceGxmSetFragmentProgram(C, s_ownF[own->prog]);
        if (s_ownP[own->prog] >= 0) { void *b; sceGxmReserveFragmentDefaultUniformBuffer(C, &b); float *p = (float *)b + s_ownP[own->prog]; const double s = sceKernelGetProcessTimeWide() * 1e-6; static uint32_t r = 1; for (int j = 0; j < 2; ++j) r = r * 1664525 + 1013904223, p[j] = (r >> 16) / 65536.0f; p[2] = fmod(s * (own->prog == 2 ? 0.9708 : -0.1), 1); p[3] = own->uv; if (own->prog == 5) { p[2] = 0.2 + 0.8 * fmod(s * 0.98 / 0.8, 1); p[3] = fmod(s * 0.12, 1); ((float *)b)[s_ownQ] = fmod(s * 0.62, 1); } }
        flatDraw(q, s_run[i].first, s_run[i].count); continue;
    }
    sceGxmSetFragmentProgram(C, k == BOX ? s_boxF : k == TEXT ? s_textF : s_picF[s_flatMat[k - FLAT].blend]); flatDraw(q, s_run[i].first, s_run[i].count); } }
static void flatState(float w, float h) { sceGxmSetFrontDepthFunc(C, SCE_GXM_DEPTH_FUNC_ALWAYS); sceGxmSetFrontDepthWriteEnable(C, SCE_GXM_DEPTH_WRITE_DISABLED); sceGxmSetFrontDepthBias(C, 0, 0); sceGxmSetCullMode(C, SCE_GXM_CULL_NONE); sceGxmSetVertexProgram(C, s_flatV); void *u; sceGxmReserveVertexDefaultUniformBuffer(C, &u); float *to = (float *)u + s_flatTo; to[0] = 2 / w; to[1] = -2 / h; to[2] = -1; to[3] = 1; }
bool gfxWindows(void) { return winOpen(); } // the pages of the menus are blurred with them
static void winDraw(Vert2 *q, int runs)
{
    if (!s_winOn) return; { Vert2 *f = q + 4 * (QUADS - 2); const float t[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } }; for (int i = 0; i < 4; ++i) f[i] = { t[i][0] * 1024, t[i][1] * 1024, 0, 0, 0xFF000000 }; }
    for (int w = 0; w < WINS; ++w) { bool any = false; for (int i = 0; i < runs; ++i) any |= s_run[i].win == w + 1; static bool was[WINS]; if (!any && !was[w]) continue; was[w] = any; sceGxmBeginScene(C, 0, s_rtWin, nullptr, nullptr, nullptr, &s_winS[w], &s_noDepth); sceGxmSetViewportEnable(C, SCE_GXM_VIEWPORT_ENABLED); flatState(s_winSize[w][0], s_winSize[w][1]); sceGxmSetFragmentProgram(C, s_boxF); flatDraw(q, QUADS - 2, 1); flatRuns(q, runs, w + 1); sceGxmEndScene(C, nullptr, nullptr); }
    const Run *u = nullptr; for (int i = 0; i < runs; ++i) if (s_run[i].kind == FLAT + HUD_BLUR && !s_run[i].win) u = &s_run[i]; if (!u) return; if (!s_blurF) { Shader *p = shader("blur_f"), *v = shader("flat_v"); if (!p || !v || !(s_blurF = make(p, 0, v->p))) return; s_blurP = index(p->p, "p"); } const uint32_t c = q[4 * u->first].c; s_blurOn = (c >> 24) / 255.0f; s_blurDark = (c & 255) / 255.0f;
    sceGxmBeginScene(C, 0, s_rtWin, nullptr, nullptr, nullptr, &s_winS[1], &s_noDepth); sceGxmSetViewportEnable(C, SCE_GXM_VIEWPORT_ENABLED); flatState(SW, SH); blurSet(&s_winT[0], false); flatDraw(q, QUADS - 1, 1); sceGxmEndScene(C, nullptr, nullptr);
}
// The security camera (the client scripts' "isextracam": it looks from one of three places, 10 seconds each): the room once more, small, every third picture.
static int CAM_W = 384, CAM_H = 216; static Block s_camArt; static SceGxmRenderTarget *s_rtCam; static SceGxmColorSurface s_camS; static bool s_camOn; static GfxView s_camV;
static bool camOpen(bool square) // square: the camera spike's of the multiplayer game, 256 x 256 as in the original
{
    if (s_camOk) return true; if (square) CAM_W = CAM_H = 256; s_camArt = block("security camera", VIDEO, CAM_W * CAM_H * 4); if (!s_camArt.p) return false; memset(s_camArt.p, 0, CAM_W * CAM_H * 4); SceGxmRenderTargetParams r = {}; r.width = CAM_W; r.height = CAM_H; r.scenesPerFrame = 1; r.multisampleMode = SCE_GXM_MULTISAMPLE_NONE; r.driverMemBlock = (SceUID)-1; const int e = sceGxmCreateRenderTarget(&r, &s_rtCam); if (e < 0) return fail("security camera", e);
    sceGxmColorSurfaceInit(&s_camS, SCE_GXM_COLOR_FORMAT_A8B8G8R8, SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE, SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT, CAM_W, CAM_H, CAM_W, s_camArt.p); sceGxmTextureInitLinear(&s_camT, s_camArt.p, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8, CAM_W, CAM_H, 1); sceGxmTextureSetMinFilter(&s_camT, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetMagFilter(&s_camT, SCE_GXM_TEXTURE_FILTER_LINEAR); sceGxmTextureSetUAddrMode(&s_camT, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(&s_camT, SCE_GXM_TEXTURE_ADDR_CLAMP); return s_camOk = true;
}
bool gfxCamWanted(void) { static bool said; const bool b = s_camOk && s_camSeen && s_frame - s_camSeen < 6 && s_frame % 3 == 0; if (b && !said) said = true, printf("VITA picture: the camera's screen is in sight\n"); return b; } // only while its screen is in sight
float gfxCamShape(void) { return (float)CAM_W / CAM_H; }
void gfxCam(const GfxView *v) { s_camOn = v; if (v) s_camV = *v; }
static void camDraw(const GfxBrush *b, int brushes, const GfxModel *mo, int mos)
{
    s_bonesFrom = 0; if (!s_camOk || !s_camOn || s_frame % 3) { g_gfxStats.camTris = 0; return; } s_camV.dt = 0; const float range = g_gfxSet.modelRange; g_gfxSet.modelRange = range * 0.35f; // far fewer dots, so coarser models
    sceGxmBeginScene(C, 0, s_rtCam, nullptr, nullptr, nullptr, &s_camS, &s_depthS); sceGxmSetViewportEnable(C, SCE_GXM_VIEWPORT_ENABLED); const unsigned was = s_camSeen; draw(&s_camV, b, brushes, mo, mos, nullptr, 0); s_camSeen = was; sceGxmEndScene(C, nullptr, nullptr); g_gfxSet.modelRange = range; s_bonesFrom = s_bones; g_gfxStats.camTris = g_gfxStats.tris;
}
// The films on the nine screens of the wall.
static float s_filmPhase, s_filmStatic, s_filmAt[2];
void gfxFilm(const SceGxmTexture *t)
{
    static const uint8_t N[128] = { 111, 130, 125, 143, 160, 104, 80, 146, 127, 106, 125, 144, 136, 127, 133, 157, 133, 132, 144, 157, 157, 157, 158, 152, 60, 0, 60, 126, 88, 86, 110, 102, 98, 112, 114, 116, 104, 109, 125, 89, 130, 127, 109, 127, 155, 184, 164, 118, 116, 126, 91, 71, 86, 90, 81, 65, 0, 54, 100, 108, 103, 105, 125, 152, 152, 150, 154, 164, 173, 172, 163, 154, 168, 157, 150, 137, 120, 119, 118, 107, 88, 76, 19, 93, 147, 136, 142, 171, 206, 166, 178, 187, 163, 143, 141, 163, 174, 123, 102, 127, 133, 138, 152, 134, 103, 131, 146, 144, 142, 141, 142, 150, 150, 149, 138, 137, 151, 151, 141, 141, 144, 141, 141, 132, 101, 31, 2, 59 }; // how much noise in the course of half a second (the picture tv_lookup)
    const uint64_t now = sceKernelGetProcessTimeWide(); const float s = (now % 1000000) * 1e-6f; s_filmStatic = N[(int)(s * 256) & 127] / 255.0f * 0.2f; s_filmPhase = s + 1.667f; static uint32_t r = 1; for (float &a : s_filmAt) r = r * 1664525 + 1013904223, a = (r >> 16) / 65536.0f;
    s_filmOn = t; s_filmT = t ? *t : s_lutT[0]; // without a video: any picture, times nothing
}
static void filmSet(const Mat &m, int film, const float (*vec)[4], float light)
{
    extern bool g_levelFilmOver; void *u; sceGxmReserveFragmentDefaultUniformBuffer(C, &u); S.lamp = nullptr; auto put = [&](const char *prog, const char *n, const float *v) { if (const SceGxmProgramParameter *q = sceGxmProgramFindParameterByName(shader(prog)->p, n)) sceGxmSetUniformDataF(u, q, 0, 4, v); }; static const float WHOLE[4] = { 0, 0, 1, 1 }, NONE[4] = {};
    if (m.film == 7) { put("we_f", "la", vec ? vec[0] : NONE); put("we_f", "lb", vec && s_filmOn ? vec[1] : NONE); return; } // the ship's name
    if (m.film == 3) { const float w[4] = { s_filmOn ? 0.5f * s_exposure : 0, 1 }; put("mi_f", "at", WHOLE); put("mi_f", "tw", w); return; } // the car: VideoBrightness 0.5
    if (m.film == 5) { const float w[4] = { s_exposure, 0.7f * vec[0][1] }; put("mo_f", "at", WHOLE); put("mo_f", "tw", w); return; } // glasses
    if (m.film == 6) { const float w[4] = { light, 0.5f }; put("mq_f", "at", vec[1]); put("mq_f", "tw", w); return; } // a door's window: VideoAlpha 0.5
    static const FProg *of; static int tv, tw, tx; if (of != m.f) { const SceGxmProgram *p = shader("mtv_f")->p; tv = index(p, "tv"); tw = index(p, "tw"); tx = index(p, "tx"); of = m.f; } float *a = (float *)u + tv, *b = (float *)u + tw; a[0] = (film & 7) / 8.0f; a[1] = (film >> 3 & 7) / 8.0f; a[2] = s_filmStatic; a[3] = s_filmPhase; b[0] = s_filmOn && !g_levelFilmOver ? 5 : 0; b[1] = s_exposure / 8; b[2] = s_filmAt[0]; b[3] = s_filmAt[1]; float *c = (float *)u + tx; c[0] = 1 / 8.0f; c[1] = 0; if (m.film == 2) a[0] = a[1] = 0, b[0] = 1, c[0] = c[1] = 1;
    if (m.film == 4) { const float *v = vec ? vec[0] : WHOLE; a[0] = v[0]; a[1] = v[1]; c[0] = v[2] - v[0]; b[0] = s_filmOn && !g_levelFilmOver ? 4 : 0; } // the monitors that show the President
}
