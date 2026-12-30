// The main menu's room as its unmoving eye sees it (README, "The main menu's room"; bake/room.cpp draws it on the Mac, roompack.h): the surfaces for the depth, one look into a picture for the colour. Part of gfx.cpp.
#include "roompack.h"
static GrHead s_gr; static uint8_t *s_grSmall; static const GrGroup *s_grGroup; static const GrThing *s_grThing; static Block s_grArt; static SceGxmTexture s_grT[GR_FACES][2]; static bool s_grHas, s_grFits, s_grNow; static const VProg *s_grV; static const FProg *s_grF;
bool gfxRoom(const char *path)
{
    s_grHas = false; const int f = sceIoOpen(path, SCE_O_RDONLY, 0); if (f < 0) return false; if (sceIoRead(f, &s_gr, sizeof s_gr) != sizeof s_gr || s_gr.magic != GR_MAGIC || s_gr.version != GR_VERSION || s_gr.at > 1 << 20) { sceIoClose(f); return fail("the room is of another version", 0); }
    s_grSmall = (uint8_t *)memalign(16, s_gr.at); s_grArt = block("the menu's room", VIDEO, s_gr.bytes); const bool ok = s_grSmall && s_grArt.p && readAt(f, 0, s_grSmall, s_gr.at) && readAt(f, s_gr.at, s_grArt.p, s_gr.bytes); sceIoClose(f);
    s_grV = vprog("wz"); s_grF = s_grV ? fprog("z", 0, s_grV) : nullptr; if (!ok || !s_grF) { if (s_grArt.p) unblock(s_grArt, true); free(s_grSmall); s_grSmall = nullptr; return false; }
    s_grGroup = (const GrGroup *)(s_grSmall + sizeof(GrHead)); s_grThing = (const GrThing *)(s_grGroup + s_gr.groups); for (int i = 0; i < GR_FACES; ++i) { const GrFace &q = s_gr.face[i]; const GpTex a = { q.light, 0, q.size, q.size, (uint8_t)q.levels, 3, 1, 0, 0 }, b = { q.colour, 0, q.half, q.half, (uint8_t)q.halfLevels, 0, 1, 0, 0 }; if (!texture(&s_grT[i][0], (const uint8_t *)s_grArt.p, a, "room") || !texture(&s_grT[i][1], (const uint8_t *)s_grArt.p, b, "room")) return false; }
    return s_grHas = true;
}
int gfxRoomThings(const float (**m)[3][4]) { *m = s_grHas ? (const float(*)[3][4])s_grThing : nullptr; return s_grHas ? s_gr.things : 0; }
void gfxRoomFits(bool all) { s_grFits = all; }
static bool roomSet(const GfxView *v) { float d = 0; for (int k = 0; k < 3 && s_grHas; ++k) d += (v->eye[k] - s_gr.eye[k]) * (v->eye[k] - s_gr.eye[k]); return s_grNow = s_grHas && s_grFits && g_gfxSet.room && d < 0.01f; }
static bool roomHas(const GfxModel &g) // is it one of the things in the picture (or another model in its place: the televisions change theirs)
{
    if (!g.still) return false; const float (*m)[4] = g.bones[0]; for (unsigned i = 0; i < s_gr.things; ++i) { const float (*q)[4] = s_grThing[i].m; if (fabsf(q[0][3] - m[0][3]) < 0.3f && fabsf(q[1][3] - m[1][3]) < 0.3f && fabsf(q[2][3] - m[2][3]) < 0.3f) return true; } return false;
}
// The glass before the moving figures is in the picture; once more over what moved behind it (marked in the stencil), nowhere else. 1: what is drawn now leaves its mark, 2: only where a mark is, 0: neither.
static void mark(int how) { sceGxmSetFrontStencilRef(C, 1); sceGxmSetFrontStencilFunc(C, how == 2 ? SCE_GXM_STENCIL_FUNC_EQUAL : SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP, how == 1 ? SCE_GXM_STENCIL_OP_REPLACE : SCE_GXM_STENCIL_OP_KEEP, 0xFF, 0xFF); }
static void roomDraw(const Seen &all)
{
    sceGxmSetVertexProgram(C, s_grV->v); S.v = s_grV; S.own = nullptr; S.uv = -1; if (S.f != s_grF) sceGxmSetFragmentProgram(C, code(s_grF)), S.f = s_grF; S.lamp = nullptr; if (S.cull != 0) sceGxmSetCullMode(C, SCE_GXM_CULL_NONE), S.cull = 0; if (S.zwrite != 1) sceGxmSetFrontDepthWriteEnable(C, SCE_GXM_DEPTH_WRITE_ENABLED), S.zwrite = 1; if (S.offset != 0) sceGxmSetFrontDepthBias(C, 0, 0), S.offset = 0;
    int face = -1; for (unsigned i = 0; i < s_gr.groups; ++i)
    {
        const GrGroup &g = s_grGroup[i]; if (!inside(all.side[0], g.lo, g.hi) || !inside(all.side[1], g.lo, g.hi) || !inside(all.side[2], g.lo, g.hi) || !inside(all.side[3], g.lo, g.hi)) continue;
        if (face != (int)g.face) { face = g.face; const GrFace &q = s_gr.face[face]; for (int k = 0; k < 2; ++k) sceGxmSetFragmentTexture(C, k, S.t[k] = &s_grT[face][k]); void *u; sceGxmReserveVertexDefaultUniformBuffer(C, &u); float *o = (float *)u; memcpy(o + s_grV->at[U_VP], s_nowVp, 64); float *w = o + s_grV->at[U_FACE]; for (int r = 0; r < 3; ++r) { for (int k = 0; k < 3; ++k) w[r * 4 + k] = r == 2 ? q.side[2][k] : (r ? -s_gr.k : s_gr.k) * q.side[r][k] + 0.5f * q.side[2][k]; w[r * 4 + 3] = -dot3(w + r * 4, s_gr.eye); } }
        stream((const uint8_t *)s_grArt.p + g.base); issue((const uint16_t *)s_grArt.p + g.index, g.count); ++g_gfxStats.groups;
    }
}
