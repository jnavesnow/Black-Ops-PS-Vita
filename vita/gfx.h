// The Vita's own picture (gfx.cpp): a map's pack from bake/bake.cpp, seen from a place.
#pragma once
#include "looks.h"
#include <stdint.h>
enum { GF_NONE, GF_OPEN, GF_HELMET, GF_CAM1, GF_CAM2, GF_MASK, GF_FROST, GF_GLASSES, GF_BULGE }; struct GfxFilter { int kind, mat, over; float p[3], overBy; }; struct GfxFlare { int quads; float at[3], strength; }; // what the scripts of a mission lay over the picture (gfxfilter.h): mat, over: display pictures (gfxFlat), -1 none; a lens flare
struct GfxView { float eye[3], fwd[3], left[3], up[3]; float tanX, tanY; float dog; int look, lookFrom; float lookPart; float dt; float exposure, sun[4], sunDir[3]; const float *fog; float blur; /* of the whole picture, in lines of 480 */ GfxFilter filter; GfxFlare flare[2]; }; // exposure: 0 = the map's; sun: colour, and whether the scripts gave it one (Dead Ops Arcade) // dog: 0..1 the fog of a dog round; look: number of a vision file (gfxLook), part of the way from lookFrom
bool gfxSun(float colour[4], float angles[2] = nullptr); // the map's own sun: linear, with its strength in colour[3], and the way its light comes from (pitch, yaw); false: it has none
extern bool g_gfxSame, g_gfxRuns; // like with like in one call (gfxsame.h, gfxrun.h)
extern bool g_gfxHeavy; // a test: list the heaviest models of the next picture
struct GfxBrush { int model; float m[3][4]; const float (*vec)[4]; bool always; /* whatever room it is in (SetForceNoCull) */ };      // a door or lift: brush model, axis in columns, origin in the last column
struct GfxModel { int shape, owner, film; float lo[3], hi[3]; const float (*bones)[3][4]; int hide[5]; float light[3]; bool still, ready, hot; const float *ground /* the plane under a figure (n, d), null: none; gfxshade.h */; const float (*vec)[4]; /* the scripts' numbers for its film (scriptVector0 and 1), null: none */ }; // bones: gfxBones(shape) of them, from the points' rest pose into the world; hide: bones whose parts are gone; light: where its light is taken; still: bones[0] holds for all
struct GfxSettings { int width, height; bool look, fog, models, layers, changing; float modelRange; bool vsync, glow; int crowd; bool shine, room, smooth, effects, faint, loose, marks, shades, flashes, shimmer, softSmoke; }; // faint: smoke below 3 % strength too // room: the menu's room as the Mac drew it; smooth: four points a pixel there
struct GfxStats { float cpu, gpu, walk, frame, fxWait; int draws, tris, groups, models, cells, cell, coarse, ease, shades, flashes, by[6][2]; float exposure; int camTris; unsigned video, memory; bool room, smooth; };
struct MarkAskIn { int mat[2]; float org[3], axis[3][3], radius; unsigned char c[4]; int age, fade; }; bool gfxMarkAsk(const MarkAskIn &); void gfxMarks(int now); extern float g_markMs[2]; extern int g_marksMade, g_marksLate; /* gfxmark.h: what shots leave on walls */
extern GfxSettings g_gfxSet; extern GfxStats g_gfxStats; extern bool g_gfxRough; /* four points a pixel turned out too slow: one, until the next start */
bool gfxOpen(void); bool gfxLoad(const char *path); unsigned gfxArt(const char *path); /* bytes of video memory it will take */ void gfxUnload(void);
int gfxLook(const char *vision);                    // -1: the map has none of that name
void gfxLight(int number, const float col[3]);      // a light that scripts change; col 0 0 0 is off
void gfxLamp(int number, const float col[3]);       // the same for any light, also those of a mixer event: the scripts work it themselves
int gfxLights(const char *event, bool second);      // all lights of a mixer event: their first or second colour
void gfxFrame(const GfxView *v, const GfxBrush *b, int brushes, const GfxModel *m = nullptr, int models = 0, const GfxModel *guns = nullptr, int gunCount = 0);
void gfxScale(int shape, float m[3][4]); // the points' own scale and middle, multiplied into m: models with ready = true bring bones that have it
struct SceGxmTexture; void gfxFilm(const struct SceGxmTexture *t);                // the video for the screens on the wall (model.film: which of its 8 x 8 films); null: black
void gfxScreen(const struct SceGxmTexture *t); // on the next frame without a map: a video over the whole screen, under the text
bool gfxCamWanted(void); float gfxCamShape(void); void gfxCam(const GfxView *v); // the security camera whose picture some screens show; null: off
bool gfxRoom(const char *path); int gfxRoomThings(const float (**m)[3][4]); void gfxRoomFits(bool all); /* the menu's room as its eye sees it (gfxroom.h); its things; are they all at their places */ bool gfxEnv(const char *path); /* the reflection cubes the guns show */ bool gfxGuns(const char *folder); bool gfxLooks(const char *path); void gfxGunLook(const GunLook &l); /* what the guns wear from now on */ int gfxGun(const char *model, const int *hide); const char *gfxGunTrouble(void); // the player's own hands and guns: a shape number once it is read; -1: not yet
struct GpBunch; int gfxBunches(const GpBunch **to);  // moving walls that may be drawn as one (gfxpack.h)
bool gfxBrushDraws(int model);                     // false: nothing of this moving wall is ever drawn

void gfxLoose(int id, const float (*m)[4], bool rest); void gfxLooseBack(void); float gfxRadius(int shape); /* a loose object of the map: here it is now (rest: to stay), null: gone; all as the map has them */ int gfxShape(const char *model); const char *gfxShapeName(int shape); int gfxBones(int shape); const float (*gfxBase(int shape))[8]; // quaternion and place of each bone at rest; null: one bone, at rest at the origin
bool gfxSeen(const float *lo, const float *hi); // could the last picture's view show something in this box
void gfxText(int x, int y, uint32_t abgr, const char *fmt, ...) __attribute__((format(printf, 4, 5))); void gfxBox(int x, int y, int w, int h, uint32_t abgr); // on the next frame, in 960 x 544
struct HudList; bool gfxFlatLoad(const char *path); bool gfxFlatFirst(const char *path); void gfxFlatStep(void); void gfxFlatWant(int material); /* for the loading page: a small store first, the next gfxFlatLoad gives it the whole one */ bool gfxFlats(void); int gfxFlat(const char *material); const char *gfxFlatName(int material); // the display's own pictures (hud.h): a material's number, -1: none of that name
bool gfxFlatTurns(int material, int *of, int *from, int *to, float *speed); // it holds several pictures side by side that take turns
void gfxFlatDraw(const HudList &h, const HudList *was, float part); // on the next frame, under the text; part of the way from the step before, where both hold the same
void gfxFinish(void); const uint32_t *gfxShown(void); extern char g_gfxError[160];
