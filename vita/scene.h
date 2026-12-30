// What the picture gets of the running game: a copy of the server's state after each engine step (scene.cpp, server thread), drawn between the last two by show.cpp (its own thread).
#pragma once
#include <stdint.h>
#include "hud.h"
#include "looks.h"
enum { SCENE_MODELS = 384, SCENE_BONES = 5120, SCENE_BRUSHES = 400, SCENE_LIGHTS = 128, SCENE_ENTS = 1024, SCENE_MOVERS = 32, SCENE_IDS = SCENE_ENTS + 8 + SCENE_MOVERS, SCENE_STILLS = 128, SCENES = 4 };
struct SceneBone { float q[4], t[3], w; };                                                          // as the engine's DObjAnimMat, from the thing itself
struct SceneModel { uint16_t ent; int16_t shape; int bone; int hide[5]; };                           // bone: first of this model's bones; -1: at rest
struct SceneThing { uint16_t ent, first, count; bool flips, animated, posed, hot; float size, org[3], q[4], lo[3], hi[3], light[3], ground[4]; int bone0, bones; }; // ground: the plane under a figure, [2] = 0: none // bone0: first of all its bones, -1: not worked out // first, count: its models; flips: changes when it was moved at once; lo, hi: around org
enum { SCENE_ROPES = 20, SCENE_ROPE = 25 }; struct SceneRope { uint16_t id; uint8_t points; float width, p[SCENE_ROPE][3]; }; // rope.cpp
struct SceneBolt { uint16_t ent; bool flips; float org[3], q[4]; }; // a thing without a model that an effect hangs on
struct SceneBrush { uint16_t ent; uint16_t model; bool flips, always; float org[3], q[4]; };
struct SceneVec { uint16_t ent; float v[2][4]; }; enum { SCENE_VECS = 32 }; extern SceneVec g_vec[SCENE_VECS]; extern volatile int g_vecs; // cgame.cpp: the numbers the client scripts give a thing for its film (scriptVector0 and 1)
struct SceneFilter { int kind, mat, over; float p[3], overBy; struct { int quads; float at[3], strength; } flare[2]; }; void vita_filters(SceneFilter &f, const float *eye); // cgame.cpp: what they lay over the whole picture
struct SceneLight { int number; float col[3]; bool own; };
struct SceneGun { GunLook look; int models; unsigned turn; float org[3], q[4]; struct Model { char name[48]; int bone, bones, hide[5]; } model[4]; }; // the hands and the gun, seen from the eye; turn: another gun was taken
struct Scene
{
    bool infrared; // seen through an infrared scope: who is hot is white
    uint64_t at; int time; float eye[3], angles[3], fov, ads; bool tied /* a scene of a mission has the player's head: the view comes from there, the stick turns it only as far as the scene lets */, tag /* and from its camera joint */, held /* that joint turns it too */, flips, cut /* another place or time than the step before: nothing slides over */, alive, above, watch; /* above: the camera over the arena (above.cpp) or behind the one who is watched; watch: another player's view, this one is out until the next round */ float span /* ms until the next step: 50, more in slow motion */, exposure, sun[4], sunDir[3], fog[9], fogTime; unsigned fogs /* how often a mission has set its fog */; float blur; /* of the whole picture (setblur) */ SceneFilter filter; int weapon, clip, stock; char gun[48]; SceneGun gun_; float sway[3], bob[2]; // added to the look and the eye (up, right)
   
    int things, models, bones, brushes, lights, bolts, ropes; SceneRope rope[SCENE_ROPES]; SceneBolt bolt[48]; SceneThing thing[SCENE_MODELS]; SceneModel model[SCENE_MODELS]; SceneBone bone[SCENE_BONES]; SceneBrush brush[SCENE_BRUSHES]; SceneLight light[SCENE_LIGHTS]; int16_t of[SCENE_IDS], brushOf[SCENE_ENTS]; HudList hud;
};
void reelStep(const Scene &s); bool reelShow(Scene &s, int time, int eyes); void reelSay(void); /* reel.cpp: what was, for the killcam */ struct SceneKillCam { bool on, own; float org[3], ang[3], fov; }; extern SceneKillCam g_killCam; extern bool g_ownBody; extern int g_engineThread; // cgame.cpp: a killcam is shown; own: not through the killer's eyes, but the camera behind the grenade, the rocket, the dog
void vita_ropes_step(Scene &s); void vita_ropes_side(void (*io)(void *, int, int)); void vita_rope_word(const char *w); struct GfxModel; struct GfxBrush; void vita_loose_step(void); void vita_loose_anew(void); int vita_loose_show(GfxModel *to, int room, GfxBrush *wall, int *walls, int roomW, const float *eye, uint64_t now, float span); /* loose.cpp */ bool vita_rope_end(int ent, int bone, float (*axis)[3], float *org); struct FxFrame; struct GfxView; void vita_ropes_draw(FxFrame &f, const GfxView &v, float part, const Scene &c, const Scene &p); // rope.cpp
float vita_blur(void); /* cgame.cpp */ void vita_mission_light(Scene &s); // mission.cpp: what the scripts of the campaign change in the picture
struct playerState_s; int vita_above_mode(void); void vita_above(Scene &s, const playerState_s &ps); bool vita_tied(const playerState_s &ps); /* mission.cpp */ extern volatile bool g_watchFar; /* from behind (X), as CG_SetThirdPerson */ float vita_above_yaw(float lx, float ly, float rx, float ry, float was, bool *fire); // above.cpp: Dead Ops Arcade
extern Scene *g_scene; extern volatile unsigned g_scenes, g_scenesShown /* pictures made of them */;            // g_scenes steps have been written; the last is g_scene[(g_scenes - 1) % SCENES]
extern volatile uint8_t g_sceneSeen[SCENE_IDS];                      // the picture says who was in sight: only they get their bones worked out
struct SceneStill { volatile int shape; float m[3][4]; }; struct SceneStillGroup { int count; uint8_t of[24]; float at[3], lo[3], hi[3]; }; extern SceneStill g_still[SCENE_STILLS]; extern SceneStillGroup g_stillGroup[SCENE_STILLS]; extern volatile int g_stillGroups; // what the client scripts put into the map and never move (client.cpp)
struct XModel; struct ClientOwn { int slot, light; const XModel *model; bool hidden; float org[3], angles[3], col[3]; }; int vita_client_own(ClientOwn *to, int max); // what the map's own client scripts have put there: models, or (light > 0) the state of a light. -1: the scripts do not run
void vita_client_step(Scene &s); void vita_client_event(const char *what);
struct SceneView { volatile bool own; volatile float yaw, pitch; };  extern SceneView g_view; // own: the player looks with the stick (show.cpp turns it each picture)
struct DObj; void vita_hidden(const DObj *o, int bone, int *to); void vita_gun_step(Scene &s); // gun.cpp
void vita_event(const char *what); const char *vita_event_next(void); // what the server tells the client scripts ("ZPO": the power is on)
struct SceneVision { volatile int to, from, ms; volatile uint64_t at; }; extern SceneVision g_vision; void vita_vision(const char *name, int ms); void vita_vision_last(const char *name, int ms); // the look a script asked for
struct SceneCam { volatile bool on; volatile float org[3], ang[3], fov; }; extern SceneCam g_cam; extern uint8_t g_film[1024]; // cgame.cpp: the security camera; which film a screen shows
extern volatile int g_opening; void vita_film_hold(void); // show.cpp: 1 a film plays while the level loads, 2 the level is ready and waits for its end
bool vita_show_open(const char *map); void vita_show_start(void);    // show.cpp
