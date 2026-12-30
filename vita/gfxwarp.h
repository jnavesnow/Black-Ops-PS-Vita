// Part of gfx.cpp: heat shimmer and the ring of a blast (the PC's "distortion" materials). They show the finished picture shifted along a normal map, so they are drawn when the scene, a texture by then, goes to the screen.
// What stands in front is told by the scene's depth, which the chip writes to memory only while such an effect was there in the last second: the first picture of one is without it.
static SceGxmTexture s_depthT; static int s_warpKeep, s_warpHeld; static const FxFrame *s_warpFx; static bool s_warpBad;
static bool warpIn(const FxFrame *f) { if (f) for (int i = 0; i < f->runs; ++i) if (s_fxMat[f->run[i].mat].g.flags & GF_WARP) return true; return false; }
static void depthAs(SceGxmTexture *t, const Block &b) { const int st = (s_rtW + 31) & ~31; sceGxmTextureInitTiled(t, b.p, SCE_GXM_TEXTURE_FORMAT_X8U24_SD, st, (s_rtH + 31) & ~31, 1); sceGxmTextureSetMinFilter(t, SCE_GXM_TEXTURE_FILTER_POINT); sceGxmTextureSetMagFilter(t, SCE_GXM_TEXTURE_FILTER_POINT); sceGxmTextureSetUAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP); sceGxmTextureSetVAddrMode(t, SCE_GXM_TEXTURE_ADDR_CLAMP); }
// Soft smoke (the PC's "zfeather"): it asks the depth of the picture before, at the place where the point was then. So two depths take turns, and the scene need not be split in two.
static Block s_depth2; static int s_depthAt; static bool s_wasThere; static int s_wasW, s_wasH; static bool s_soft2;
static Block &depthNow(void) { return s_depthAt ? s_depth2 : s_depth; }
static void warpBefore(bool may) // before the scene begins
{
    s_warpFx = nullptr; s_softNow = false; s_warpHeld = may && g_gfxSet.shimmer && s_warpKeep > 0; if (s_warpKeep > 0) --s_warpKeep; if (!may) { s_wasThere = false; return; }
    bool soft = g_gfxSet.softSmoke && s_fxMats; if (soft && !s_soft2) { s_soft2 = true; s_depth2 = block("the depth before", freeVideo() >= s_depth.size + (1u << 20) ? VIDEO : MAIN, s_depth.size); if (!s_depth2.p) printf("VITA no soft smoke: %s\n", g_gfxError); } soft = soft && s_depth2.p;
    if (soft) { if (s_wasThere && s_wasW == s_rtW && s_wasH == s_rtH) depthAs(&s_softT, depthNow()), s_softNow = true; s_depthAt = !s_depthAt; } else s_depthAt = 0;
    const int st = (s_rtW + 31) & ~31; sceGxmDepthStencilSurfaceInit(&s_depthS, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24, SCE_GXM_DEPTH_STENCIL_SURFACE_TILED, st, depthNow().p, nullptr);
    sceGxmDepthStencilSurfaceSetForceStoreMode(&s_depthS, s_warpHeld || soft ? SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED : SCE_GXM_DEPTH_STENCIL_FORCE_STORE_DISABLED); s_wasThere = soft; s_wasW = s_rtW; s_wasH = s_rtH;
}
static void warpAfter(void) { memcpy(s_vpWas, s_vp, sizeof s_vpWas); } // the scene is drawn: its view is the one before now
static void warpSee(const FxFrame *f) { if (g_gfxSet.shimmer && warpIn(f)) s_warpKeep = 60, s_warpFx = f; }
static void warpDraw(bool shine) // over the picture on the screen
{
    if (!s_warpFx || !s_warpHeld || s_warpBad) return; const FxFrame &f = *s_warpFx; static const VProg *v; static const FProg *p[4][2]; if (!v) { v = vprog("fw"); if (!v) { s_warpBad = true; return; } }
    depthAs(&s_depthT, depthNow());
    const int look = g_gfxSet.look; static const char *const name[4] = { "fwc", "fwcb", "fwl", "fwlb" }; const int which = look * 2 + shine; sceGxmSetVertexProgram(C, v->v); bool first = true; int n = 0; const float unit = sqrtf(s_vp[4] * s_vp[4] + s_vp[5] * s_vp[5] + s_vp[6] * s_vp[6]) / 2; // one unit, one unit away, in parts of the picture's height
    for (int i = 0; i < f.runs; ++i)
    {
        const FxRun &r = f.run[i]; const FxMat &m = s_fxMat[r.mat]; if (!(m.g.flags & GF_WARP)) continue; const FProg *&o = p[which][m.g.blend == GP_ADD]; if (!o) { o = fprog(name[which], m.g.blend, v); if (!o) { s_warpBad = true; printf("VITA no shimmer: %s\n", g_gfxError); break; } }
        sceGxmSetFragmentProgram(C, o->f[0]); if (first) { sceGxmSetFragmentTexture(C, 0, &s_sceneT); if (look) sceGxmSetFragmentTexture(C, 1, &s_lutT[s_lutAt]); if (shine) sceGxmSetFragmentTexture(C, 2, &s_glowT[2]); sceGxmSetFragmentTexture(C, 4, &s_depthT); first = false; }
        sceGxmSetFragmentTexture(C, 3, m.m.t[0]); void *u; sceGxmReserveVertexDefaultUniformBuffer(C, &u); float *w = (float *)u; if (v->at[U_VP] >= 0) memcpy(w + v->at[U_VP], s_vp, 64); if (v->at[U_FX] >= 0) { float *x = w + v->at[U_FX]; x[0] = x[1] = 0; x[2] = m.g.feather; x[3] = m.g.eye; } if (v->at[U_FALL] >= 0) { float *x = w + v->at[U_FALL]; x[0] = m.g.fall[0] * unit; x[1] = m.g.fall[1] * unit; x[2] = x[3] = 0; }
        sceGxmSetVertexStream(C, 0, f.toV); sceGxmDraw(C, SCE_GXM_PRIMITIVE_TRIANGLES, SCE_GXM_INDEX_FORMAT_U16, f.toI + r.first, r.count); ++n;
    }
    static bool said; if (n && !said) { said = true; printf("VITA shimmer: %d draws\n", n); } flatState(SW, SH);
}
