// What the game's effects (fx.cpp) hand to the picture (gfxfx.h), anew for each picture.
#pragma once
#include <stdint.h>
enum { FX_VERTS = 8192, FX_INDICES = 16384, FX_RUNS = 1024, FX_CLOUDS = 128, FX_MODELS = 64, FX_LIGHTS = 32 };
struct FxRun { int16_t mat; uint16_t count; uint32_t first; };                                              // triangles of one material, in the order they were made
struct FxCloud { int16_t mat; uint16_t first, count; bool gauss; float m[3][4], axis[2][2], colour[4]; };   // axis: the way across a particle (right, up), for x and y
struct FxModel { int shape; float m[3][4]; };
struct FxLight { float p[3], r, c[3]; };                                                                    // gfxflash.h
struct FxFrame { uint8_t *v, *toV; uint16_t *i, *toI; int verts, indices, runs, clouds, models; FxRun run[FX_RUNS]; FxCloud cloud[FX_CLOUDS]; FxModel model[FX_MODELS]; int lights; FxLight light[FX_LIGHTS]; }; // v: the engine's GfxPackedVertex, 32 bytes; toV, toI: where the chip reads them
bool gfxFxLoad(const char *path); bool gfxFxThere(void); const char *gfxFxName(int mat); int gfxFxMany(void); bool gfxFxRoofed(int mat, const float *p); /* the PC does not draw this material here: it is under a roof (drips, snow) */ void gfxFxLight(const float *p, float *to); int gfxFxMat(const char *material); FxFrame *gfxFxFrame(const FxFrame *not_); void gfxFxRooms(void); void gfxFxHide(FxFrame *f); void gfxFxSend(FxFrame *f); /* all is in it: the used part to the chip */ // -1: none of that name; the frame to fill for the next picture, null: no effects
void vita_fx_hold(void); struct GfxView; struct Scene; void vita_fx_start(const GfxView &v, float part, const Scene &c, const Scene &p); FxFrame *vita_fx_take(void);              // fx.cpp: the next picture's view is known; its effects if they are ready within a millisecond, else the last ones, null: none
