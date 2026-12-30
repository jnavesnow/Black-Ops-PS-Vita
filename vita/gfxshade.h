// The shadows of the figures nearby (README, "Shadows of figures"). The PC draws the lights' views into shadow maps; here each of the nearest figures is laid flat along its main light onto the ground it stands on,
// in its coarsest shape, once per point (the stencil), and takes away as much as that light gives there: what the light grid says of the place, colour by colour. No picture of its own, a few calls a figure. Part of gfx.cpp.
enum { SHADES = 4 }; static const float SHADE_FAR = 800, SHADE_FULL = 550;
static void shades(void)
{
    if (!g_gfxSet.shades || !s_fxNow || s_grNow) return; struct Who { int own; float d; } who[SHADES]; int n = 0; static const VProg *vk, *vm; static const FProg *fk, *fm; if (!vk) { vk = vprog("ku"); vm = vprog("mu"); fk = vk ? fprog("sh", GP_MUL, vk) : nullptr; fm = vm ? fprog("sh", GP_MUL, vm) : nullptr; } if (!fk || !fm) return;
    for (int i = 0; i < s_owns; ++i)
    {
        const Own &o = s_own[i]; if (o.set != &s_map || !o.from->ground || o.from->hot || o.shape->bones < 40 || !o.shape->moves || o.from->still) continue; bool had = false; for (int k = 0; k < n; ++k) had |= s_own[who[k].own].from->owner == o.from->owner; if (had) continue; // the body speaks for the figure
        float d = 0; for (int k = 0; k < 3; ++k) { const float x = (o.from->lo[k] + o.from->hi[k]) / 2 - V->eye[k]; d += x * x; } d = sqrtf(d); if (d > SHADE_FAR) continue; int at = n < SHADES ? n++ : SHADES; if (at == SHADES) { if (d >= who[SHADES - 1].d) continue; at = SHADES - 1; } for (; at > 0 && who[at - 1].d > d; --at) who[at] = who[at - 1]; who[at] = { i, d };
    }
    if (!n) return; const float *const vp = s_nowVp; static float flat[SHADES][16]; bool any = false; for (int i = 0; i < n; ++i)
    {
        const Own &o = s_own[who[i].own]; const float *g = o.from->ground; float L[3] = { o.ldir[0], o.ldir[1], o.ldir[2] }, part = fminf(1, (SHADE_FAR - who[i].d) / (SHADE_FAR - SHADE_FULL)) * o.air[3] / s_eye[3], f[4] = { 1, 1, 1, 1 }, least = 1; const float down = dot3(L, g); if (down < 0.05f) continue; // from the side or below: nothing on the ground
        for (int k = 0; k < 3; ++k) { const float a = o.cube[4][k] * o.cube[4][k] * (31.875f / 8) + 0.002f, b = o.lcol[k] * down; f[k] = 1 - (1 - sqrtf(a / (a + b))) * part; } { const float grey = (f[0] + f[1] + f[2]) / 3; for (int k = 0; k < 3; ++k) f[k] = (f[k] + grey) / 2, least = fminf(least, f[k]); } // half way to grey: the walls' own shadows also hold the light that comes back from the ground, which the grid does not know
         if (least > 0.96f) continue;
        if (L[2] < 0.5f) { const float w = sqrtf(0.75f / fmaxf(1e-6f, L[0] * L[0] + L[1] * L[1])); L[0] *= w; L[1] *= w; L[2] = 0.5f; } const float nl = dot3(L, g); if (nl < 0.2f) continue; // no longer than 1.7 times the figure
        float *q = flat[i]; for (int r = 0; r < 4; ++r) { const float x = dot3(vp + r * 4, L) / nl; for (int k = 0; k < 4; ++k) q[r * 4 + k] = vp[r * 4 + k] - x * (g[k] - (k == 3 ? 0.4f : 0)); }
        if (!any) { any = true; sceGxmSetFrontStencilRef(C, 0); sceGxmSetFrontStencilFunc(C, SCE_GXM_STENCIL_FUNC_EQUAL, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_INCR, 0x7F, 0x7F); sceGxmSetCullMode(C, SCE_GXM_CULL_NONE); sceGxmSetFrontDepthWriteEnable(C, SCE_GXM_DEPTH_WRITE_DISABLED); sceGxmSetFrontDepthBias(C, -1, -4); }
        s_nowVp = q; const FProg *was = nullptr; const int owner = o.from->owner; for (int j = 0; j < s_owns; ++j)
        {
            const Own &e = s_own[j]; if (e.set != &s_map || e.from->owner != owner || e.from->ground != g) continue; const GpShape &sh = *e.shape; int l = 3; while (l > 0 && (sh.dist[l] < 0 || !sh.parts[l])) --l; const VProg *v = sh.moves ? vk : vm; const FProg *w = sh.moves ? fk : fm; bool set = false;
            for (int k = 0; k < sh.parts[l]; ++k)
            {
                const int p = sh.part[l] + k; const Mat &m = s_map.mat[s_map.part[p].mat]; if (m.sort >= 10) continue; const GpSkin *skin = sh.moves ? &s_map.skin[sh.skin + p - sh.part[0]] : nullptr; if (skin && partGone(*skin, e.from->hide)) continue;
                if (!set) { set = true; if (was != w) { sceGxmSetVertexProgram(C, v->v); sceGxmSetFragmentProgram(C, code(w)); void *u; sceGxmReserveFragmentDefaultUniformBuffer(C, &u); memcpy((float *)u + w->dyn, f, 16); was = w; } float *u = uniforms(v, 1); if (v->at[U_M] >= 0) memcpy(u + v->at[U_M], e.m, 48); if (v->bones >= 0) sceGxmSetVertexUniformBuffer(C, v->bones, e.bones); }
                stream(s_map.sv + s_map.part[p].base); if (v->bones >= 0) sceGxmSetVertexStream(C, 1, s_map.weight + skin->weights); issue(s_map.si + s_map.part[p].index, s_map.part[p].count);
            }
        }
        ++g_gfxStats.shades;
    }
    s_nowVp = vp; if (!any) return; mark(0); S.v = nullptr; S.f = nullptr; S.lamp = nullptr; S.own = nullptr; S.uv = -1; S.cull = S.zwrite = S.offset = -1;
}
