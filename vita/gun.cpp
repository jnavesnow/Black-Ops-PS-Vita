// The hands and the gun of the first person, by the original's own client code (cgame/cg_weapons.cpp, bgame/bg_weapons_view.cpp): the server of this test has no client, so it gets a client's
// state here, worked out once an engine step; the picture blends between two steps.
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server/sv_game.h>
#include <cgame_mp/cg_local_mp.h>
#include <cgame/cg_local.h>
#include <cgame/cg_weapons.h>
#include <cgame_mp/cg_view_mp.h>
#include <bgame/bg_weapons_def.h>
#include <bgame/bg_weapons.h>
#include <bgame/bg_weapons_view.h>
#include <xanim/xmodel.h>
#include <xanim/dobj.h>
#include <xanim/dobj_utils.h>
#include <xanim/xanim.h>
#include <qcommon/dobj_management.h>
#include <universal/com_math.h>
#include <clientscript/scr_const.h>
#include <bgame/bg_misc.h>
#include <xanim/dobj_skel.h>
#include <universal/com_math_anglevectors.h>
#include <malloc.h>
#include "scene.h"
#include "cgame.h"
#include "join.h"
extern XModel *cached_models[512]; extern cg_s *cgArray; void __cdecl CG_DamageFeedback(int localClientNum, int yawByte, int pitchByte, int damage); extern const dvar_s *bg_fallDamageMaxHeight, *bg_fallDamageMinHeight;
static cg_s *C; static ViewModelInfo s_info; static int s_weapon, s_model; static const XModel *s_hands; static DObj *s_obj; enum { GUN_OBJ = 1536 };
static int s_seen, s_hit; static bool s_noammo; bool vita_noammo(void) { const bool was = s_noammo; s_noammo = false; return was; } // the gun in the hand is empty: another one (vita_pad_command)
static void *take(unsigned n) { return calloc(1, n); } static void *takeI(int n) { return calloc(1, n); } static void give(void *p, int, scriptInstance_t) { free(p); }
// G_PlayerEvent: a shot; the server has just thrown the dice for its kick
void vita_gun_fired(int client, const float *recoilSpeed, const float *kick) { if (client != g_me || !C) return; for (int k = 0; k < 3; ++k) C->recoilSpeed[k] = recoilSpeed[k], C->kickAVel[k] = kick[k]; }
// ChangeViewmodelDobj without the client's lists
static bool build(const playerState_s *ps, int w, int model, XModel *hands)
{
    const WeaponVariantDef *v = BG_GetWeaponVariantDef(w); const WeaponDef *d = BG_GetWeaponDef(w); if (!d->gunXModel || !d->gunXModel[model]) { static int told = -1; if (told != w) told = w, printf("VITA no gun model %d of %s\n", model, v->szInternalName); return false; }
    if (s_obj) Com_SafeClientDObjFree(GUN_OBJ, 0); s_obj = nullptr; s_info.viewModelDObj = nullptr; if (s_info.tree) { XAnimFreeTree(s_info.tree, give, SCRIPTINSTANCE_SERVER); s_info.tree = nullptr; }
    if (!s_info.anims) s_info.anims = XAnimCreateAnims("VIEWMODEL", 66, take); CG_CreateWeaponViewModelXAnim(&s_info, v); s_info.tree = XAnimCreateTree(s_info.anims, take);
    DObjModel_s m[4]; memset(m, 0, sizeof m); int n = 0; m[n++].model = hands; m[n].boneName = d->weapType == WEAPTYPE_MELEE ? scr_const.tag_knife_attach : scr_const.tag_weapon; m[n++].model = d->gunXModel[model]; const WeaponVariantDef *second = nullptr; if (d->bDualWield) { second = BG_GetWeaponVariantDef(d->dualWieldWeaponIndex); const WeaponDef *e = BG_GetWeaponDef(d->dualWieldWeaponIndex); m[n].boneName = scr_const.tag_weapon1; m[n++].model = e->gunXModel[0]; }
    s_obj = s_info.viewModelDObj = Com_ClientDObjCreate(m, n, s_info.tree, GUN_OBJ, 0); if (!s_obj) return false; s_info.hand[0].iPrevAnim = s_info.hand[1].iPrevAnim = -1;
    XAnimClearTreeGoalWeights(s_info.tree, 0, 0, -1); XAnimSetGoalWeight(s_obj, 0, 1, 0, 1, 0, 1, 0, -1); XAnimSetGoalWeight(s_obj, BG_GetAmmoInClip(ps, w) ? 1 : 2, 1, 0, 1, 0, 1, 0, -1); if (*v->szXAnims[65]) { XAnimSetGoalWeight(s_obj, 65, 1, 0, 0, 0, 1, 0, -1); XAnimSetTime(s_info.tree, 65, 1, -1); }
    memset(s_info.partBits, 0, sizeof s_info.partBits); const WeaponVariantDef *tags = d->inventoryType == WEAPINVENTORY_ALTMODE && !d->bUseOnlyAltWeaoponHideTagsInAltMode ? BG_GetWeaponVariantDef(ps->lastWeaponAltModeSwitch) : v; CG_SetWeaponHidePartBits(tags, &s_info, s_obj, -1); if (second) CG_SetWeaponHidePartBits(second, &s_info, s_obj, 2); DObjSetHidePartBits(s_obj, s_info.partBits); return true;
}
void vita_gun_step(Scene &s)
{
    SceneGun &g = s.gun_; g.models = 0; for (int k = 0; k < 3; ++k) s.sway[k] = 0; s.bob[0] = s.bob[1] = 0; const gentity_s *me = &g_entities[g_me]; const playerState_s &ps = me->client->ps;
    if (!C) { C = cgArray; /* the engine has made it with the level (CL_AllocatePerLocalClientMemory) */ if (!C) C = (cg_s *)memalign(128, sizeof(cg_s)); if (!C) return; memset((void *)C, 0, sizeof(cg_s)); cgArray = C; cg_viewModelArray = &s_info; C->resetWeaponStateFlag = 1; C->snap = C->nextSnap = (snapshot_s *)C->activeSnapshotsMP[0]; C->landTime = -1000; s_seen = ps.predictableEventSequence; s_hit = ps.damageEvent; C->playerEntity.bPositionToADS = 1; for (int k = 0; k < 4; ++k) for (int a = 0; a < 3; ++a) C->viewModelAxis[k][a] = k == a; }
    if (ps.pm_type == 4 || ps.pm_type == 5 || ps.pm_type >= 9 || ps.eFlags & 0x300) return;
    memcpy((void *)&C->predictedPlayerState, &ps, sizeof ps); C->time = level.time; C->frametime = 50; C->fBobCycle = BG_GetBobCycle(&ps); const float *vel = ps.velocity; C->xyspeed = sqrtf(vel[0] * vel[0] + vel[1] * vel[1]);
    const int w = BG_GetViewmodelWeaponIndex(&ps); if (w <= 0) { static int told; if (level.time > told + 1000) told = level.time, printf("VITA no weapon in the hand: weapon %d state %d alt %d\n", ps.weapon, ps.weaponstate, ps.lastWeaponAltModeSwitch); return; } const int model = BG_GetPlayerWeaponModel(&ps, w); XModel *hands = ps.viewmodelIndex > 0 && ps.viewmodelIndex < 512 ? cached_models[ps.viewmodelIndex] : nullptr; if (!hands) hands = BG_GetWeaponDef(w)->handXModel; if (!hands) { static int told = -1; if (told != w) told = w, printf("VITA no hands for %s\n", BG_GetWeaponVariantDef(w)->szInternalName); return; }
    { // a hit (CG_TransitionPlayerState) and a landing (CG_EntityEvent)
        AnglesToAxis(ps.viewangles, C->refdef.viewaxis); C->snap->serverTime = level.time; if (ps.damageEvent != s_hit && ps.damageCount) { CG_DamageFeedback(0, ps.damageYaw, ps.damagePitch, ps.damageCount); C->damageTime = level.time; } s_hit = ps.damageEvent;
        if (ps.predictableEventSequence < s_seen || ps.predictableEventSequence > s_seen + 4) s_seen = ps.predictableEventSequence > 4 ? ps.predictableEventSequence - 4 : 0;
        for (; s_seen < ps.predictableEventSequence; ++s_seen)
        {
            const int e = ps.predictableEvents[s_seen & 3], parm = ps.predictableEventParms[s_seen & 3]; int dip = 0; if (e == EV_NOAMMO) s_noammo = true; if (e >= 111 && e <= 141) dip = parm; else if (e >= 142 && e <= 172) { const float h = parm * 0.01f * (bg_fallDamageMaxHeight->current.value - bg_fallDamageMinHeight->current.value) + bg_fallDamageMinHeight->current.value; dip = h > 12 ? (int)((h - 12) / 26 * 4 + 4) : 0; if (dip > 24) dip = 24; }
            if (dip > 0) C->landChange = -(float)dip, C->landTime = C->time;
        }
    }
    const int since = C->time - C->landTime; const float land = since < 0 ? 0 : since < 150 ? C->landChange * since / 150 : since < 450 ? C->landChange * (450 - since) / 300 : 0;
    { // CG_OffsetFirstPersonView: the view's own sway, bob and kick
        viewState_t vs; memset(&vs, 0, sizeof vs); vs.ps = &C->predictedPlayerState; vs.damageTime = C->damageTime ? C->damageTime - ps.deltaTime : 0; vs.v_dmg_pitch = C->v_dmg_pitch; vs.v_dmg_roll = C->v_dmg_roll; vs.time = C->time - ps.deltaTime; vs.xyspeed = C->xyspeed; vs.frametime = 0.05f; vs.fLastIdleFactor = C->playerEntity.fLastIdleFactor; vs.weapIdleTime = &C->weapIdleTime; float a[3]; BG_CalculateViewMovementAngles(&vs, a); CG_KickAngles(C); for (int k = 0; k < 3; ++k) s.sway[k] = a[k] + C->kickAngles[k];
        s.bob[0] = land + BG_CalculateViewMovement_VerticalBobFactor(&C->predictedPlayerState, C->fBobCycle, C->xyspeed); s.bob[1] = BG_CalculateViewMovement_HorizontalBobFactor(&C->predictedPlayerState, C->fBobCycle, C->xyspeed); if (s.tag) s.bob[0] = s.bob[1] = 0; if (s.held) s.sway[0] = s.sway[1] = s.sway[2] = 0; // the eye is on a joint: nothing is added to it
    }
    const bool other = w != s_weapon || model != s_model || hands != s_hands || !s_obj; if (other) { s_weapon = w; s_model = model; s_hands = hands; if (!build(&C->predictedPlayerState, w, model, hands)) { s_weapon = 0; static int told; if (level.time > told + 1000) told = level.time, printf("VITA gun not built: %s\n", BG_GetWeaponVariantDef(w)->szInternalName); return; } }
    WeaponRunXModelAnims(0, &C->predictedPlayerState, &s_info, 0); C->prevViewmodelWeapon = w;
    if (XAnimTree_s *t = s_obj->localTree; t && t->children) { XAnimState st; memset(&st, 0, sizeof st); bool has; XAnimUpdateOldTime(s_obj, t->children, &st, 0.05f, 1, &has); if (t->children) { g_vitaNoteEnt = 0xffff; XAnimUpdateTimeAndNotetrack(s_obj, t->children, 0.05f, 2); g_vitaNoteEnt = -1; } }
    if (BG_IsAimDownSightWeapon(w)) { if (ps.fWeaponPosFrac == 1) C->playerEntity.bPositionToADS = 0; else if (ps.fWeaponPosFrac == 0) C->playerEntity.bPositionToADS = 1; C->playerEntity.fLastWeaponPosFrac = ps.fWeaponPosFrac; }
    weaponState_t ws; memset(&ws, 0, sizeof ws); float org[3], ang[3]; CG_BuildWeaponState(C, &ws); BG_CalculateWeaponMovement(&ws, org, ang); CG_SaveWeaponState(&ws, C); org[2] += land * 0.25f; if (!BG_IsAimDownSightWeapon(w)) for (int k = 0; k < 3; ++k) ang[k] -= C->kickAngles[k];
    const WeaponDef *d = BG_GetWeaponDef(w); if (d->overlayReticle && ps.fWeaponPosFrac > 0.95f) return; if (s.bones + s_obj->numBones > SCENE_BONES) return;
    int all[5] = { -1, -1, -1, -1, -1 }; if (!SV_DObjCreateSkelForBones(s_obj, all)) DObjCalcSkel(s_obj, all); memcpy(&s.bone[s.bones], DObjGetRotTransArray(s_obj), s_obj->numBones * sizeof(SceneBone));
    static const bool say = strstr(GetCommandLineA(), "vita_gunsay"); static int said; if (say && (other || level.time > said + 1000)) { said = level.time; printf("VITA gun at %d: %d %s model %d state %d flags %x frac %.2f bones %d hide %x %x %x %x %x org %.1f %.1f %.1f ang %.0f %.0f %.0f root %.1f %.1f %.1f\n", level.time, w, BG_GetWeaponVariantDef(w)->szInternalName, model, ps.weaponstate, ps.weapFlags, ps.fWeaponPosFrac, s_obj->numBones, s_info.partBits[0], s_info.partBits[1], s_info.partBits[2], s_info.partBits[3], s_info.partBits[4], org[0], org[1], org[2], ang[0], ang[1], ang[2], s.bone[s.bones + 20].t[0], s.bone[s.bones + 20].t[1], s.bone[s.bones + 20].t[2]); }
    static unsigned turn; if (other) ++turn; g.turn = turn; { const WeaponVariantDef *lv = BG_GetWeaponVariantDef(d->inventoryType == WEAPINVENTORY_ALTMODE ? ps.lastWeaponAltModeSwitch : w); static const char *const as = strstr(GetCommandLineA(), "vita_look "); unsigned opt = BG_PlayerWeaponOptions(&ps, ps.weapon).i; if (as) { int n = 1, k = 0; for (const char *q = as + 10; *q && *q != ' '; ++q) n += *q == ','; k = level.time / 2000 % n; const char *q = as + 10; while (k--) q = strchr(q, ',') + 1; opt = atoi(q); } /* vita_look N,N...: for tests, the next every two seconds */ vita_gun_look(g.look, lv, opt); } memcpy(g.org, org, 12); AnglesToQuat(ang, g.q); int bone = 0; for (int k = 0; k < s_obj->numModels && g.models < 4; bone += s_obj->models[k++]->numBones) { SceneGun::Model &m = g.model[g.models++]; snprintf(m.name, sizeof m.name, "%s", s_obj->models[k]->name); m.bone = s.bones + bone; m.bones = s_obj->models[k]->numBones; vita_hidden(s_obj, bone, m.hide); } s.bones += s_obj->numBones;
}
