// The campaign's soldiers: aiming and shooting, suppression, cover, prone, turrets, grenades, reactions.
// Taken over from the campaign code of T5JOOL / OpenBLOPS-NX (GPL-3.0, by NaGaa95 and the OpenBLOPS team), which has the same
// origin as this engine; made by build/x/genhuman2.py, then fitted to this engine by hand. Everything a soldier has beyond
// the multiplayer's actor lives in actor_sp_ext_t. Used only through AIFuncTable's row for humans and the builtins of
// g_scr_sp_campaign.cpp: Zombies' own code (actor_zombie_exposed.cpp) is not touched.
#include "actor_human_sp.h"
#include <game/actor_aim.h>
#include <xanim/xanim.h>
#include <game/actor_senses.h>
#include <game/actor_state.h>
#include <game/actor_events.h>
#include <game/actor_navigation.h>
#include <game/actor_orientation.h>
#include <game/actor_animapi.h>
#include <game/actor_corpse.h>
#include <game/actor_team_move.h>
#include <game/actor_badplace.h>
#include <game/actor_exposed.h>
#include <game/actor_generic.h>
#include <game/actor_threat.h>
#include <game/actor_script_cmd.h>
#include <game/actor_zombie_exposed.h>
#include <game/g_actor_prone.h>
#include <game/g_bsp.h>
#include <game/sentient.h>
#include <game/turret.h>
#include <game/pathnode.h>
#include <game/bullet.h>
#include <game/g_weapon.h>
#include <game/g_missile.h>
#include <game/g_debug.h>
#include <EffectsCore/fx_system.h>
#include <game_mp/actor_mp.h>
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <game_mp/g_spawn_mp.h>
#include <game_mp/g_combat_mp.h>
#include <game_mp/g_scr_main_mp.h>
#include <bgame/bg_misc.h>
#include <bgame/bg_actor_prone.h>
#include <bgame/bg_weapons.h>
#include <bgame/bg_weapons_def.h>
#include <server/sv_world.h>
#include <server/sv_game.h>
#include <clientscript/cscr_vm.h>
#include <clientscript/cscr_stringlist.h>
#include <clientscript/scr_const.h>
#include <qcommon/cm_trace.h>
#include <qcommon/dobj_management.h>
#include <xanim/xmodel_utils.h>
#include <xanim/dobj.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include <universal/dvar.h>
#include <cmath>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include "g_scr_sp_ai.h"
#include "g_scr_sp_ai_cmds.h"
#include "g_anim_commands_sp.h"
#include "g_sp_levelstart.h"
#include <game/actor_event_listeners.h>

// SP dvars only the soldiers read (Actor_Human_RegisterDvars)
static const dvar_t *ai_accu_player_lateral_speed;
const dvar_t *ai_debugGrenadeHintArc;
static const dvar_t *ai_friendlyFireBlockDuration;
static const dvar_t *ai_reactFeature;
static const dvar_t *ai_coverFlankCheckRad;
static const dvar_t *ai_coverFlankDistToCover;
static const dvar_t *ai_coverFlankMaxAngle;
static const dvar_t *ai_coverScore_engagement;
static const dvar_t *ai_showSuppression;
static const dvar_t *ai_coverScore_coverType;
extern badplace_t g_badplaces[];
static const dvar_t *ai_coverScore_flanking;
static const dvar_t *ai_coverScore_nodeAngle;
static const dvar_t *ai_coverScore_playerLos;
static const dvar_t *ai_coverScore_priority;
static const dvar_t *ai_coverScore_targetDir;
static const dvar_t *ai_coverScore_visibility;

void Actor_Human_RegisterDvars()
{
    G_RegisterHumanCoverDvars_SP();
    ai_accu_player_lateral_speed = _Dvar_RegisterFloat("ai_accu_player_lateral_speed", 250.0f, 10.0f, 10000.0f, 0x4000u, "");
    ai_debugGrenadeHintArc = _Dvar_RegisterFloat("ai_debugGrenadeHintArc", 150.0f, 0.0f, 180.0f, 0x80u, "");
    ai_friendlyFireBlockDuration = _Dvar_RegisterInt("ai_friendlyFireBlockDuration", 2000, 0, 0x7fffffff, 0x3080u, "");
    ai_reactFeature = _Dvar_RegisterBool("ai_reactFeature", true, 0x4080u, "");
}

#define G_CubaDebugEnabled_SP() false
static bool Actor_IsSuppressed_SP(const actor_s *self) { return self->suppressionStartTime > 0; }
void Actor_StopUseTurret_SP(actor_s *self); // g_scr_sp_ai_cmds.cpp
void Actor_ClearTurret_SP(actor_s *self);
void __cdecl ConvertQuatToMat(const DObjAnimMat *mat, float (*axis)[3]);

static bool __cdecl Vec3AddPartialOffset(
    const float *origin,
    const float *offset,
    float step,
    float *result,
    float *remainder)
{
    const float x = offset[0];
    volatile float xx = x * x;
    volatile float yy = offset[1] * offset[1];
    volatile float zz = offset[2] * offset[2];
    volatile float lengthSquared = xx + yy;
    lengthSquared = lengthSquared + zz;
    if (lengthSquared == 0.0f)
        return false;

    const float number = lengthSquared;
    unsigned int bits;
    memcpy(&bits, &number, sizeof(bits));
    bits = 0x5f3759dfu - ((bits >> 1) | (bits & 0x80000000u));
    float inverse;
    memcpy(&inverse, &bits, sizeof(inverse));
    volatile float correction = lengthSquared * 0.5f;
    correction = correction * inverse;
    correction = correction * inverse;
    correction = 1.5f - correction;
    volatile float fraction = correction * inverse;
    fraction = fraction * step;

    if (fraction < 1.0f)
    {
        const float startX = origin[0];
        volatile float totalY = origin[1] + offset[1];
        volatile float totalZ = origin[2] + offset[2];
        volatile float totalX = startX + x;
        volatile float moved = x * fraction;
        result[0] = moved + startX;
        volatile float remainingX = totalX - result[0];
        moved = fraction * offset[1];
        result[1] = moved + origin[1];
        moved = fraction * offset[2];
        result[2] = moved + origin[2];
        remainder[0] = remainingX;
        remainder[1] = totalY - result[1];
        remainder[2] = totalZ - result[2];
    }
    else
    {
        result[0] = origin[0] + x;
        result[1] = origin[1] + offset[1];
        result[2] = origin[2] + offset[2];
        remainder[0] = 0.0f;
        remainder[1] = 0.0f;
        remainder[2] = 0.0f;
    }
    return true;
}

extern float g_grenadeHints[512][3]; // actor_zombie_exposed.cpp
extern unsigned int g_grenadeHintCount;
static float G_CanDamageProduct_SP(float a, float b) { return a * b; }
static float G_CanDamageSum_SP(float a, float b) { return a + b; }
static void G_CanDamageCentroid_SP(const gentity_s *ent, const float *mins, const float *maxs, float *out)
{
    float axis[3][3];
    AnglesToAxis(ent->r.currentAngles, axis);
    float offset[3];
    for (int i = 0; i < 3; ++i)
        offset[i] = G_CanDamageProduct_SP(G_CanDamageSum_SP(mins[i], maxs[i]), 0.5f);
    for (int i = 0; i < 3; ++i)
    {
        const float xz = G_CanDamageSum_SP(G_CanDamageProduct_SP(offset[0], axis[0][i]),
                                           G_CanDamageProduct_SP(offset[2], axis[2][i]));
        out[i] = G_CanDamageSum_SP(G_CanDamageSum_SP(xz, G_CanDamageProduct_SP(offset[1], axis[1][i])),
                                   ent->r.currentOrigin[i]);
    }
}

static bool G_CanDamageOutsideCone_SP(const float *point, const float *origin, float coneAngleCos,
                                      const float *coneDirection, bool sentient)
{
    if (coneAngleCos == -1.0f || !coneDirection)
        return false;
    const float dx = point[0] - origin[0];
    const float dy = point[1] - origin[1];
    const float dz = point[2] - origin[2];
    const float x = G_CanDamageProduct_SP(dx, dx);
    const float y = G_CanDamageProduct_SP(dy, dy);
    const float z = G_CanDamageProduct_SP(dz, dz);
    float length = sqrtf(sentient ? G_CanDamageSum_SP(G_CanDamageSum_SP(x, z), y)
                                  : G_CanDamageSum_SP(G_CanDamageSum_SP(z, y), x));
    if (length <= 0.0f)
        length = 1.0f;
    volatile float scale = 1.0f / length;
    const float dot = G_CanDamageSum_SP(
        G_CanDamageSum_SP(G_CanDamageProduct_SP(coneDirection[2], G_CanDamageProduct_SP(dz, scale)),
                          G_CanDamageProduct_SP(coneDirection[1], G_CanDamageProduct_SP(dy, scale))),
        G_CanDamageProduct_SP(coneDirection[0], G_CanDamageProduct_SP(dx, scale)));
    return coneAngleCos > dot;
}

static int __cdecl G_CanDamage_SP(gentity_s *targ, const float *targetPos, gentity_s *ignoreEnt, const float *origin,
                          float radius, float coneAngleCos, const float *coneDirection, float height,
                          bool midpoint, int contentMask)
{
    if (!(targ->flags & 0x405C0008))
    {
        const float dx = origin[0] - targetPos[0];
        const float dz = origin[2] - targetPos[2];
        const float dy = origin[1] - targetPos[1];
        const float distanceSquared = G_CanDamageSum_SP(
            G_CanDamageSum_SP(G_CanDamageProduct_SP(dx, dx), G_CanDamageProduct_SP(dz, dz)),
            G_CanDamageProduct_SP(dy, dy));
        if (distanceSquared >= G_CanDamageProduct_SP(radius, radius))
            return 0;
    }

    col_context_t context(contentMask);
    context.init_locational(targ->s.number, ignoreEnt ? ignoreEnt->s.number : ENTITYNUM_NONE);
    float points[5][3];
    if (targ->sentient)
    {
        const float width = targ->client ? 8.0f : 15.0f;
        const float dx = origin[0] - targetPos[0];
        const float dy = origin[1] - targetPos[1];
        float length = sqrtf(G_CanDamageSum_SP(G_CanDamageProduct_SP(dx, dx), G_CanDamageProduct_SP(dy, dy)));
        if (length <= 0.0f)
            length = 1.0f;
        volatile float scale = 1.0f / length;
        const float right[3] = {-G_CanDamageProduct_SP(dy, scale), G_CanDamageProduct_SP(dx, scale),
                                G_CanDamageProduct_SP(0.0f, scale)};
        float eye[3];
        if (height == 0.0f)
        {
            Sentient_GetEyePosition(targ->sentient, eye);
            height = eye[2] - targ->r.currentOrigin[2];
        }
        const float halfHeight = G_CanDamageProduct_SP(height, 0.5f);
        for (int i = 0; i < 3; ++i)
        {
            points[0][i] = midpoint ? G_CanDamageProduct_SP(G_CanDamageSum_SP(eye[i], targetPos[i]), 0.5f) : targetPos[i];
            if (!midpoint && i == 2)
                points[0][i] = G_CanDamageSum_SP(points[0][i], halfHeight);
            const float nearSide = G_CanDamageSum_SP(G_CanDamageProduct_SP(width, right[i]), points[0][i]);
            const float farSide = G_CanDamageSum_SP(G_CanDamageProduct_SP(-width, right[i]), points[0][i]);
            points[1][i] = points[2][i] = nearSide;
            points[3][i] = points[4][i] = farSide;
        }
        points[1][2] = G_CanDamageSum_SP(points[1][2], halfHeight);
        points[2][2] -= halfHeight;
        points[3][2] = G_CanDamageSum_SP(points[3][2], halfHeight);
        points[4][2] -= halfHeight;
    }
    else
    {
        float upper[3];
        if (targ->classname == scr_const.script_model && targ->model)
        {
            float mins[3], maxs[3];
            DObjPhysicsGetBounds(Com_GetServerDObj(targ->s.number), mins, maxs);
            G_CanDamageCentroid_SP(targ, mins, maxs, points[0]);
            for (int i = 0; i < 3; ++i)
                upper[i] = G_CanDamageSum_SP(maxs[i], targ->r.currentOrigin[i]);
        }
        else
        {
            G_CanDamageCentroid_SP(targ, targ->r.mins, targ->r.maxs, points[0]);
            Vec3Copy(targ->r.absmax, upper);
        }
        float forward[3];
        for (int i = 0; i < 3; ++i)
            forward[i] = origin[i] - points[0][i];
        float length = sqrtf(G_CanDamageSum_SP(
            G_CanDamageSum_SP(G_CanDamageProduct_SP(forward[2], forward[2]), G_CanDamageProduct_SP(forward[0], forward[0])),
            G_CanDamageProduct_SP(forward[1], forward[1])));
        if (length <= 0.0f)
            length = 1.0f;
        volatile float scale = 1.0f / length;
        for (float &value : forward)
            value = G_CanDamageProduct_SP(value, scale);
        float right[3] = {-forward[1], forward[0], 0.0f};
        length = sqrtf(G_CanDamageSum_SP(G_CanDamageProduct_SP(right[1], right[1]), G_CanDamageProduct_SP(right[0], right[0])));
        if (length <= 0.0f)
            length = 1.0f;
        scale = 1.0f / length;
        for (float &value : right)
            value = G_CanDamageProduct_SP(value, scale);
        const float up[3] = {
            G_CanDamageProduct_SP(right[2], forward[1]) - G_CanDamageProduct_SP(forward[2], right[1]),
            G_CanDamageProduct_SP(forward[2], right[0]) - G_CanDamageProduct_SP(right[2], forward[0]),
            G_CanDamageProduct_SP(right[1], forward[0]) - G_CanDamageProduct_SP(right[0], forward[1])};
        float corner[3];
        for (int i = 0; i < 3; ++i)
            corner[i] = upper[i] - points[0][i];
        const float rightRadius = G_CanDamageSum_SP(fabsf(G_CanDamageProduct_SP(corner[0], right[0])),
                                                     fabsf(G_CanDamageProduct_SP(corner[1], right[1])));
        const float upRadius = G_CanDamageSum_SP(
            G_CanDamageSum_SP(fabsf(G_CanDamageProduct_SP(corner[1], up[1])), fabsf(G_CanDamageProduct_SP(corner[0], up[0]))),
            fabsf(G_CanDamageProduct_SP(corner[2], up[2])));
        for (int i = 0; i < 3; ++i)
        {
            const float side = G_CanDamageProduct_SP(rightRadius, right[i]);
            const float height = G_CanDamageProduct_SP(upRadius, up[i]);
            const float nearSide = G_CanDamageSum_SP(points[0][i], side);
            const float farSide = points[0][i] - side;
            points[1][i] = G_CanDamageSum_SP(nearSide, height);
            points[2][i] = G_CanDamageSum_SP(farSide, height);
            points[3][i] = nearSide - height;
            points[4][i] = farSide - height;
        }
    }

    int hitnum = -1;
    for (const auto &point : points)
        if (!G_CanDamageOutsideCone_SP(point, origin, coneAngleCos, coneDirection, targ->sentient != nullptr)
            && SV_SightTracePoint(&hitnum, origin, point, &context))
            return 1;
    return 0;
}

static void G_ActorTouch(gentity_s *ent, int numTouch, const int *touchEnts)
{
    for ( int i = 0; i < numTouch; ++i )
    {
        int j;
        for ( j = 0; j < i && touchEnts[j] != touchEnts[i]; ++j )
            ;
        if ( j != i )
            continue;

        gentity_s *other = &g_entities[touchEnts[i]];
        if ( Scr_IsSystemActive(1u, SCRIPTINSTANCE_SERVER) )
        {
            Scr_AddEntity(other, SCRIPTINSTANCE_SERVER);
            Scr_Notify(ent, scr_const.touch, 1u);
            Scr_AddEntity(ent, SCRIPTINSTANCE_SERVER);
            Scr_Notify(other, scr_const.touch, 1u);
        }
        if ( entityHandlers[ent->handler].touch )
            entityHandlers[ent->handler].touch(ent, other, 1);
        if ( entityHandlers[other->handler].touch )
            entityHandlers[other->handler].touch(other, ent, 1);
    }
}

#define G_StoreAnimCommand_SP G_StoreAnimCommand
using actor_suppression_s = actor_sp_ext_t::actor_suppression_s;

static int G_ProneTimeSubtract_SP(int time, int delta);
static int G_ProneTruncate_SP(double value);
static float G_PronePitchNormalize_SP(float pitch);
static float Actor_ShotLength_SP(const float *v, int first, int second, int third);
static void Actor_NormalizeShot_SP(float *v, int first, int second, int third);
static void Actor_ShotSide_SP(const float *direction, const float *up, float *side, int first, int second, int third);
static float Actor_PlayerLateralAccuracy_SP(actor_s *self, sentient_s *enemy);
static float Actor_WeaponGraphAccuracy_SP(actor_s *self, sentient_s *enemy, const WeaponVariantDef *weapon, bool player);
static float Actor_ShotAccuracy_SP(actor_s *self, float accuracyMod, const weaponParms *wp);
static float Actor_ShotTargetBias_SP(const sentient_s *enemy);
static void Actor_ShootHitTarget_SP(sentient_s *enemy, unsigned short tag, float accuracy, int perfectAim, weaponParms *wp);
static void Actor_ShootHit_SP(actor_s *self, float accuracy, int perfectAim, weaponParms *wp);
static void Actor_ShootMiss_SP(sentient_s *enemy, float accuracy, weaponParms *wp);
static void Actor_ShootNonSentient_SP(const float *target, weaponParms *wp);
static void Actor_RotateShot_SP(float *out, const float *axis, const float *point, float degrees);
static void Actor_ClampShotDirection_SP(weaponParms *wp);
static void Actor_ClearPlayerMissRay_SP(const float *start, const float *origin, const float *mins, const float *maxs, float *forward);
static int Actor_ElapsedTime_SP(int now, int then);
static int Actor_SelectSuppression_SP(const actor_s *self, const sentient_s *suppressor);
static bool Actor_CanSuppress_SP(actor_s *self);
static void Actor_BulletWhizby_SP(actor_s *self, sentient_s *suppressor, const float *start, const float *end, const float *closest);
static void Actor_LinePoint_SP(const float *point, const float *start, const float *end, float *out);
static void Actor_AnimReact_SP(actor_s *self);
static float Actor_VolumeDistanceSquared_SP(const float *point, const float *origin);
struct PathAwayInfo_SP
{
    float origin[3];
    float radius;
    float radiusSq;
    float startDistSq;
    float bestDistSq;
    pathnode_t *bestNode;
    int planes;
    float (*normal)[2];
    float *dist;
};
static int Path_AStarAway_SP(path_t *path, team_t team, const float *start, pathnode_t *from, const float *goal, int includeGoal, int negotiation, PathAwayInfo_SP *info, int ignoreBadPlaces);
static int Path_FindAwayFrom_SP(path_t *path, team_t team, const float *start, pathnode_t *from, const float *danger, float radius, float (*normal)[2], float *dist, int planes, int negotiation, bool escape);
static bool Actor_IsGoalInAnyBadPlace_SP(const float *pos);
static bool Actor_ClaimedNodeSeesEnemyNode_SP(actor_s *self);
static bool Actor_EnemyRecentlyVisible_SP(actor_s *self, int checkNode);
static bool Actor_IsEnemyAlongPath_SP(actor_s *self, const float *enemyPos, const float *lookaheadPos, int hadPath);
static bool Actor_CheckStopForEnemy_SP(actor_s *self, bool enemyKnown, pathnode_t *node, int hadPath);
static float s_coverFlankTraceHeight = 15.0f;
static float Actor_Human_CoverDistance_SP(actor_s *self, const pathnode_t *node);
static float Actor_Human_CoverEngagement_SP(actor_s *self, const pathnode_t *node);
static float Actor_Human_CoverNodeAngle_SP(actor_s *self, const pathnode_t *node);
static float Actor_Human_CoverTargetDirection_SP(actor_s *self, const pathnode_t *node);
static bool Actor_Human_FlankTrace_SP(const float *start, const float *end, float angle, float distance, float radius);
static float Actor_Human_CoverFlanking_SP(actor_s *self, const pathnode_t *node);
static float Actor_Human_CoverScore_SP(actor_s *self, const pathnode_t *node);
static int Actor_Human_FilterCover_SP(actor_s *self, pathsort_t *nodes, int count, gentity_s *volume);
static int __cdecl Actor_Human_CoverCompare_SP(const void *left, const void *right);
static int Actor_Human_FindCover_SP(actor_s *self, pathnode_t **output, int requested);
static bool Actor_Human_NodeInsideGoal_SP(const pathnode_t *node, const actor_goal_s *goal);
static pathnode_t *Actor_Human_SelectCover_SP(actor_s *self);
static void Actor_TryPathToArrivalPos_SP(actor_s *self);
static void Actor_FindPathToGoal_SP(actor_s *self);
static bool Actor_Human_NearFixedGoal_SP(const float *point, const float *goal);
static bool Actor_Human_HoldingFixedGoal_SP(actor_s *self);
static bool Actor_Human_FixedGoalSafe_SP(actor_s *self);
static bool Actor_Human_FindPathToNode_SP(actor_s *self, pathnode_t *node);
static void Actor_Human_FindPathToFixedGoal_SP(actor_s *self);
static bool Actor_Human_ArrivalGoalNear_SP(const float *point, const float *goal);
static bool Actor_Exposed_ShouldClearCombatPath_SP(actor_s *self);
static void Actor_Exposed_CheckCodeStop_SP(actor_s *self);
static void Actor_Exposed_DecideSubState_SP(actor_s *self);
static bool Actor_Human_NodeEngagesPoint_SP(const float *point, const pathnode_t *node, const float *angles);
static bool Actor_Human_NodeAnimThreat_SP(actor_s *self, const pathnode_t *node, bool regardlessVisible);
static void Actor_Human_ExposedCombat_SP(actor_s *self);
static bool Actor_Human_ClearShot_SP(actor_s *self);
static void Actor_Human_ExposedDecideSubState_SP(actor_s *self);
static bool Actor_Human_NearPathEnd_SP(actor_s *self);
static void Actor_Human_ExposedNonCombat_SP(actor_s *self);
static team_t Actor_TurretOpposingTeam_SP(team_t team);
static bool Actor_ChainNodeAvailable_SP(actor_s *self, const pathnode_t *node);
static void Actor_ChainSelect_SP(pathnode_t *candidate, pathnode_t **selected, unsigned int *count);
static pathnode_t *Actor_ChainForward_SP(int minDepth, int maxDepth, pathnode_t *node, actor_s *self);
static pathnode_t *Actor_ChainAlternateForward_SP(int minDepth, int maxDepth, pathnode_t *node, actor_s *self);
static pathnode_t *Actor_ChainBackward_SP(int maxDepth, int minDepth, pathnode_t *node, actor_s *self);
static pathnode_t *Actor_ChainOutside_SP(int minDepth, int maxDepth, pathnode_t *root, actor_s *self, bool onlyFreeTime);
static pathnode_t *Actor_SelectChainNode_SP(pathnode_t *nearest, int minOffset, int maxOffset, actor_s *self, short fallback);
static pathnode_t *Sentient_ActualChainPos_SP(sentient_s *sentient);
static void Actor_FollowChain_SP(actor_s *self, sentient_s *target, int minOffset, int maxOffset);
static float Actor_TurretTagYaw_SP(const float *direction);
static bool Actor_TurretPointNearGoal_SP(const float *point, const actor_goal_s *goal, float buffer);
static void Actor_TurretAnimClear_SP(gentity_s *ent, XAnimTree_s *tree, unsigned int index);
static void Actor_TurretAnimWeight_SP(gentity_s *ent, DObj *obj, XAnimTree_s *tree, unsigned int index, float weight);
static bool Actor_TurretMovePointError_SP(float *point, float *error, float step);
static void Actor_TurretAnglesError_SP(float *angles, float *error, float step);
static actor_think_result_t Actor_TurretAbort_SP(actor_s *self, const char *message);
static int Actor_TurretSightTrace_SP(const float *start, const float *end, int pass1, int pass2);
static bool Actor_TurretCandidateFarther_SP(const gentity_s *turret, const actor_s *self);
static bool Actor_CanUseAutoTurret_SP(actor_s *self, gentity_s *turret);
bool __fastcall Actor_CoverArrival_Start_SP(actor_s *self, ai_state_t);
void __fastcall Actor_CoverArrival_Finish_SP(actor_s *, ai_state_t);
bool __fastcall Actor_CoverArrival_Resume_SP(actor_s *, ai_state_t);
actor_think_result_t __fastcall Actor_CoverArrival_Think_SP(actor_s *self);

// ---------------------------------------------------------------- g_actor_prone.cpp (campaign)

static int G_ProneTimeSubtract_SP(int time, int delta)
{
    return std::bit_cast<int>(static_cast<uint32_t>(time) - static_cast<uint32_t>(delta));
}

static int G_ProneTruncate_SP(double value)
{
    return value >= -2147483648.0 && value < 2147483648.0
        ? static_cast<int>(value) : (std::numeric_limits<int>::min)();
}

int __cdecl G_ActorProneDuration_SP(double seconds)
{
    return G_ProneTruncate_SP(seconds * 1000.0);
}

void __cdecl G_ActorProneAnimGoal_SP(actor_s *actor, DObj *obj, XAnimTree_s *tree,
    unsigned int animIndex, float weight, float goalTime, float rate, bool complete)
{
    const int command = G_StoreAnimCommand_SP(actor->ent, tree, 3, animIndex, 0,
        weight, goalTime, rate, complete ? 1 : 0);
    if (complete)
        XAnimSetCompleteGoalWeight(obj, animIndex, weight, goalTime, rate, 0, 0, 0, command);
    else
        XAnimSetGoalWeight(obj, animIndex, weight, goalTime, rate, 0, 0, 0, command);
}

void __cdecl G_EnterActorProne_SP(actor_s *actor, int duration)
{
    actor_prone_info_s *prone = &actor->ProneInfo;
    if (BG_ActorIsProne(prone, level.time))
    {
        if (!prone->iProneTrans || duration == prone->iProneTrans)
            return;
        const float fraction = static_cast<float>(BG_GetActorProneFraction(prone, level.time));
        if (fraction < 1.0f)
        {
            const float elapsed = static_cast<float>(duration) * fraction;
            prone->iProneTime = G_ProneTimeSubtract_SP(level.time, G_ProneTruncate_SP(elapsed));
        }
        prone->iProneTrans = duration;
        return;
    }
    prone->bCorpseOrientation = false;
    prone->iProneTime = level.time;
    prone->prone = true;
    actor->Physics.prone = true;
    prone->iProneTrans = duration;
    actor->bProneOK = BG_CheckProne(nullptr, actor->ent->s.number,
        actor->ent->r.currentOrigin, 15.0f, 48.0f, actor->ent->r.currentAngles[1],
        &prone->fTorsoPitch, &prone->fWaistPitch, false, true, true, 1,
        PCT_ACTOR, 50.0f);
}

void __cdecl G_ExitActorProne_SP(actor_s *actor, int duration)
{
    actor_prone_info_s *prone = &actor->ProneInfo;
    if (!BG_ActorIsProne(prone, level.time))
        return;
    if (prone->iProneTrans && duration != prone->iProneTrans)
    {
        const float fraction = static_cast<float>(BG_GetActorProneFraction(prone, level.time));
        const float elapsed = static_cast<float>(duration) * fraction;
        prone->iProneTime = G_ProneTimeSubtract_SP(level.time, G_ProneTruncate_SP(elapsed));
    }
    else
        prone->iProneTime = level.time;
    prone->iProneTrans = std::bit_cast<int>(0u - static_cast<uint32_t>(duration));
}

static float G_PronePitchNormalize_SP(float pitch)
{
    const float turns = pitch * 0.00277777784503996372222900390625f;
    const float shifted = turns + 0.5f;
    const uint32_t sign = std::bit_cast<uint32_t>(shifted) & 0x80000000u;
    const float magic = std::bit_cast<float>(0x4b000000u | sign);
    const float rounded = static_cast<float>(shifted + magic) - magic;
    const float difference = rounded - shifted;
    const float signedZero = std::bit_cast<float>(sign);
    const float correction = !(difference <= signedZero) ? 1.0f : 0.0f;
    const float floorValue = rounded - correction;
    return (turns - floorValue) * 360.0f;
}

void __cdecl G_UpdateActorProne_SP(actor_s *actor, bool performTrace)
{
    actor_prone_info_s *prone = &actor->ProneInfo;
    if (performTrace)
        actor->bProneOK = BG_CheckProne(nullptr, actor->ent->s.number,
            actor->ent->r.currentOrigin, 15.0f, 48.0f, actor->ent->r.currentAngles[1],
            &prone->fTorsoPitch, &prone->fWaistPitch, true, true, true, 1,
            PCT_ACTOR, 50.0f);
    else
        actor->fProneLastDiff = 360.0f;
    const float difference = G_PronePitchNormalize_SP(prone->fWaistPitch);
    if (actor->fProneLastDiff == difference)
        return;
    float lowWeight = 0.0f, highWeight = 0.0f;
    float weight;
    if (difference < 0.0f)
    {
        weight = actor->fInvProneAnimLowPitch * difference;
        if (weight > 0.99f)
            weight = 0.99f;
        lowWeight = weight;
    }
    else
    {
        weight = actor->fInvProneAnimHighPitch * difference;
        if (weight > 0.99f)
            weight = 0.99f;
        highWeight = weight;
    }
    const float levelWeight = 1.0f - weight;
    DObj *obj = Com_GetServerDObj(actor->ent->s.number);
    XAnimTree_s *tree = G_GetActorAnimTree(actor);
    G_ActorProneAnimGoal_SP(actor, obj, tree, Actor_SP_ProneAnimNodes(actor)[0],
        lowWeight, 0.05f, 1.0f, false);
    G_ActorProneAnimGoal_SP(actor, obj, tree, Actor_SP_ProneAnimNodes(actor)[1],
        levelWeight, 0.05f, 1.0f, false);
    G_ActorProneAnimGoal_SP(actor, obj, tree, Actor_SP_ProneAnimNodes(actor)[2],
        highWeight, 0.05f, 1.0f, false);
    actor->fProneLastDiff = difference;
}


// ---------------------------------------------------------------- actor_aim.cpp

static float Actor_ShotLength_SP(const float *v, int first, int second, int third)
{
    const volatile float a = v[first] * v[first];
    const volatile float b = v[second] * v[second];
    const volatile float c = v[third] * v[third];
    const volatile float ab = a + b;
    return sqrtf(ab + c);
}

static void Actor_NormalizeShot_SP(float *v, int first, int second, int third)
{
    float length = Actor_ShotLength_SP(v, first, second, third);
    if (-length >= 0.0f)
        length = 1.0f;
    const float inverse = 1.0f / length;
    for (int i = 0; i != 3; ++i)
        v[i] = v[i] * inverse;
}

static void Actor_ShotSide_SP(const float *direction, const float *up, float *side,
    int first, int second, int third)
{
    const volatile float yz = direction[1] * up[2];
    const volatile float zy = direction[2] * up[1];
    const volatile float zx = direction[2] * up[0];
    const volatile float xz = direction[0] * up[2];
    const volatile float xy = direction[0] * up[1];
    const volatile float yx = direction[1] * up[0];
    side[0] = yz - zy;
    side[1] = zx - xz;
    side[2] = xy - yx;
    Actor_NormalizeShot_SP(side, first, second, third);
}

static float Actor_PlayerLateralAccuracy_SP(actor_s *self, sentient_s *enemy)
{
    float origin[3], target[3], direction[3];
    Sentient_GetOrigin(self->sentient, origin);
    Sentient_GetOrigin(enemy, target);
    for (int i = 0; i != 3; ++i)
        direction[i] = target[i] - origin[i];
    Actor_NormalizeShot_SP(direction, 2, 1, 0);
    const float *velocity = enemy->ent->client->ps.velocity;
    const volatile float z = velocity[2] * direction[2];
    const volatile float y = velocity[1] * -direction[0];
    const volatile float x = velocity[0] * direction[1];
    const volatile float zy = z + y;
    const float speed = fabsf(zy + x);
    const float limit = ai_accu_player_lateral_speed->current.value;
    float capped = speed;
    if (speed - limit >= 0.0f)
        capped = limit;
    float bounded = 0.0f;
    if (!(-speed >= 0.0f))
        bounded = capped;
    const volatile float ratio = bounded / limit;
    float accuracy = 1.0f - ratio;
    if (0.1f > accuracy)
        accuracy = 0.1f;
    return accuracy;
}

static float Actor_WeaponGraphAccuracy_SP(actor_s *self, sentient_s *enemy,
    const WeaponVariantDef *weapon, bool player)
{
    float origin[3], target[3], direction[3];
    Sentient_GetOrigin(self->sentient, origin);
    Sentient_GetOrigin(enemy, target);
    for (int i = 0; i != 3; ++i)
        direction[i] = origin[i] - target[i];
    float fraction = Actor_ShotLength_SP(direction, 2, player ? 0 : 1, player ? 1 : 0);
    if (player)
        fraction = fraction * ai_accuracyDistScale->current.value;
    fraction = fraction * 0.00025f;
    if (fraction > 1.0f)
        fraction = 1.0f;
    const int graph = player ? 1 : 0;
    const WeaponDef *def = weapon->weapDef;
    if (!def->accuracyGraphKnots[graph] || !def->accuracyGraphKnotCount[graph])
    {
        const char *name = BG_WeaponName(BG_GetWeaponIndex(weapon));
        if (player)
            Com_Error(ERR_DROP, "\x15No 'AI vs Player' accuracy graph for weapon '%s'", name);
        else
            Com_Error(ERR_DROP, "\x15No 'AI vs AI' accuracy graph for weapon '%s'", name);
    }
    return static_cast<float>(GraphGetValueFromFraction(def->accuracyGraphKnotCount[graph],
        def->accuracyGraphKnots[graph], fraction));
}

static float Actor_ShotAccuracy_SP(actor_s *self, float accuracyMod, const weaponParms *wp)
{
    sentient_s *enemy = Actor_GetTargetSentient(self);
    const bool player = enemy->ent->client != nullptr;
    const float graph = Actor_WeaponGraphAccuracy_SP(self, enemy, wp->weapVariantDef, player);
    float stance = 1.0f, lateral = 1.0f, sight = 1.0f;
    if (player)
    {
        const int flags = enemy->ent->client->ps.pm_flags;
        stance = flags & 1 ? 0.5f : (flags & 2 ? 0.75f : 1.0f);
        lateral = Actor_PlayerLateralAccuracy_SP(self, enemy);
        sight = self->playerSightAccuracy;
    }
    volatile float accuracy = self->accuracy * enemy->attackerAccuracy;
    accuracy = accuracy * accuracyMod;
    accuracy = accuracy * graph;
    accuracy = accuracy * stance;
    accuracy = accuracy * lateral;
    accuracy = accuracy * sight;
    float capped = 1.0f;
    if (!(accuracy - 1.0f >= 0.0f))
        capped = accuracy;
    float result = 0.0f;
    if (!(-accuracy >= 0.0f))
        result = capped;
    self->debugLastAccuracy = result;
    self->debugWeaponAccuracy = graph;
    return result;
}

static float Actor_ShotTargetBias_SP(const sentient_s *enemy)
{
    return enemy->ent->actor ? 6.0f : 10.0f;
}

static void Actor_ShootHitTarget_SP(sentient_s *enemy, unsigned short tag,
    float accuracy, int perfectAim, weaponParms *wp)
{
    float point[3], tagMatrix[4][3];
    if (tag && G_DObjGetWorldTagMatrix(enemy->ent, tag, tagMatrix))
        Vec3Copy(tagMatrix[3], point);
    else
        Sentient_GetEyePosition(enemy, point);
    const float bias = Actor_ShotTargetBias_SP(enemy);
    if (!perfectAim)
    {
        float direction[3], side[3];
        for (int i = 0; i != 3; ++i)
            direction[i] = point[i] - wp->muzzleTrace[i];
        Actor_NormalizeShot_SP(direction, 1, 2, 0);
        Actor_ShotSide_SP(direction, wp->up, side, 2, 1, 0);
        float horizontalScale, verticalScale;
        if (enemy->ent->client)
        {
            horizontalScale = 8.0f;
            verticalScale = -44.0f;
        }
        else
        {
            const float inverseAccuracy = 1.0f - accuracy;
            const volatile float width = inverseAccuracy * 0.9f;
            const volatile float baseWidth = width + 0.1f;
            horizontalScale = baseWidth * 15.0f;
            const volatile float height = (inverseAccuracy + 1.0f) * 0.5f;
            verticalScale = height * -44.0f;
        }
        const float horizontal = static_cast<float>(G_crandom() * horizontalScale);
        const float vertical = static_cast<float>(static_cast<double>(G_random()) * verticalScale + bias);
        for (int i = 0; i != 3; ++i)
        {
            const volatile float sideways = side[i] * horizontal;
            const volatile float offset = sideways + point[i];
            const volatile float upward = wp->up[i] * vertical;
            point[i] = upward + offset;
        }
    }
    for (int i = 0; i != 3; ++i)
        wp->forward[i] = point[i] - wp->muzzleTrace[i];
    Actor_NormalizeShot_SP(wp->forward, 0, 1, 2);
}

static void Actor_ShootHit_SP(actor_s *self, float accuracy, int perfectAim, weaponParms *wp)
{
    ++self->hitCount;
    self->missCount = 0;
    sentient_s *sentient = self->sentient;
    unsigned short tag = 0;
    if (sentient->scriptTargetEnt.number &&
        sentient->targetEnt.number == sentient->scriptTargetEnt.number)
        tag = sentient->scriptTargetTag;
    sentient_s *enemy = sentient->targetEnt.ent()->sentient;
    Actor_ShootHitTarget_SP(enemy, tag, accuracy, perfectAim, wp);
}

static void Actor_ShootMiss_SP(sentient_s *enemy, float accuracy, weaponParms *wp)
{
    static float missRadius = 6969.0f;
    if (missRadius == 6969.0f)
    {
        const volatile float square = 15.0f * 15.0f;
        const volatile float twoSquares = square * 2.0f;
        missRadius = sqrtf(twoSquares * 3.0f);
    }
    float point[3], direction[3], side[3];
    Sentient_GetEyePosition(enemy, point);
    for (int i = 0; i != 3; ++i)
        direction[i] = point[i] - wp->muzzleTrace[i];
    Actor_NormalizeShot_SP(direction, 1, 2, 0);
    Actor_ShotSide_SP(direction, wp->up, side, 2, 1, 0);
    const int sign = G_random() > 0.5f ? 1 : -1;
    float horizontal, inverseAccuracy = 0.0f;
    if (enemy->ent->client)
        horizontal = static_cast<float>((static_cast<double>(G_random()) + 1.0) * 8.0 * sign);
    else
    {
        inverseAccuracy = 1.0f - accuracy;
        horizontal = static_cast<float>((static_cast<double>(G_random()) * inverseAccuracy * 10.0 + missRadius) * sign);
    }
    for (int i = 0; i != 3; ++i)
    {
        const volatile float setback = direction[i] * -16.0f;
        const volatile float offset = setback + point[i];
        const volatile float sideways = side[i] * horizontal;
        point[i] = sideways + offset;
    }
    float vertical;
    if (enemy->ent->client)
    {
        const float bias = Actor_ShotTargetBias_SP(enemy);
        vertical = static_cast<float>(bias - static_cast<double>(G_random()) * 44.0);
    }
    else
        vertical = static_cast<float>(G_crandom() * inverseAccuracy * -22.0);
    for (int i = 0; i != 3; ++i)
    {
        const volatile float upward = wp->up[i] * vertical;
        const volatile float offset = upward + point[i];
        wp->forward[i] = offset - wp->muzzleTrace[i];
    }
    Actor_NormalizeShot_SP(wp->forward, 0, 1, 2);
}

static void Actor_ShootNonSentient_SP(const float *target, weaponParms *wp)
{
    float direction[3], side[3], point[3];
    for (int i = 0; i != 3; ++i)
        direction[i] = target[i] - wp->muzzleTrace[i];
    Actor_NormalizeShot_SP(direction, 2, 0, 1);
    Actor_ShotSide_SP(direction, wp->up, side, 1, 2, 0);
    const float horizontal = static_cast<float>(G_crandom() * 8.0);
    for (int i = 0; i != 3; ++i)
    {
        const volatile float sideways = side[i] * horizontal;
        point[i] = sideways + target[i];
    }
    const float vertical = static_cast<float>(G_crandom() * 8.0);
    for (int i = 0; i != 3; ++i)
    {
        const volatile float upward = wp->up[i] * vertical;
        const volatile float offset = upward + point[i];
        wp->forward[i] = offset - wp->muzzleTrace[i];
    }
    Actor_NormalizeShot_SP(wp->forward, 0, 1, 2);
}

static void Actor_RotateShot_SP(float *out, const float *axis, const float *point, float degrees)
{
    float squared[3], right[3], up[3];
    for (int i = 0; i != 3; ++i)
        squared[i] = axis[i] * axis[i];
    int least = squared[0] > squared[1] ? 1 : 0;
    if (squared[least] > squared[2])
        least = 2;
    for (int i = 0; i != 3; ++i)
        right[i] = axis[i] * -axis[least];
    right[least] = right[least] + 1.0f;
    Actor_NormalizeShot_SP(right, 2, 1, 0);
    const volatile float yz = right[1] * axis[2];
    const volatile float zy = right[2] * axis[1];
    const volatile float zx = right[2] * axis[0];
    const volatile float xz = right[0] * axis[2];
    const volatile float xy = right[0] * axis[1];
    const volatile float yx = right[1] * axis[0];
    up[0] = yz - zy;
    up[1] = zx - xz;
    up[2] = xy - yx;
    float m[3][3], im[3][3], zrot[3][3] = {}, temporary[3][3], rotation[3][3];
    for (int i = 0; i != 3; ++i)
    {
        m[i][0] = right[i];
        m[i][1] = up[i];
        m[i][2] = axis[i];
        im[0][i] = right[i];
        im[1][i] = up[i];
        im[2][i] = axis[i];
    }
    const float radians = degrees * 0.01745329238474369f;
    const float sine = static_cast<float>(sin(static_cast<double>(radians)));
    const float cosine = static_cast<float>(cos(static_cast<double>(radians)));
    zrot[0][0] = cosine;
    zrot[0][1] = sine;
    zrot[1][0] = -sine;
    zrot[1][1] = cosine;
    zrot[2][2] = 1.0f;
    for (int r = 0; r != 3; ++r)
        for (int c = 0; c != 3; ++c)
        {
            const volatile float y = m[r][1] * zrot[1][c];
            const volatile float z = m[r][2] * zrot[2][c];
            const volatile float x = m[r][0] * zrot[0][c];
            const volatile float yzProduct = y + z;
            temporary[r][c] = yzProduct + x;
        }
    for (int r = 0; r != 3; ++r)
        for (int c = 0; c != 3; ++c)
        {
            const volatile float y = temporary[r][1] * im[1][c];
            const volatile float x = temporary[r][0] * im[0][c];
            const volatile float z = temporary[r][2] * im[2][c];
            const volatile float yxProduct = y + x;
            rotation[r][c] = yxProduct + z;
        }
    for (int r = 0; r != 3; ++r)
    {
        const volatile float x = rotation[r][0] * point[0];
        const volatile float z = rotation[r][2] * point[2];
        const volatile float y = rotation[r][1] * point[1];
        const volatile float xzProduct = x + z;
        out[r] = xzProduct + y;
    }
}

static void Actor_ClampShotDirection_SP(weaponParms *wp)
{
    const volatile float y = wp->gunForward[1] * wp->forward[1];
    const volatile float z = wp->gunForward[2] * wp->forward[2];
    const volatile float x = wp->gunForward[0] * wp->forward[0];
    const volatile float yz = y + z;
    const float alignment = fabsf(yz + x);
    if (0.9659199714660645f > alignment)
    {
        float axis[3], result[3];
        Actor_ShotSide_SP(wp->gunForward, wp->forward, axis, 2, 0, 1);
        Actor_RotateShot_SP(result, axis, wp->gunForward, 15.0f);
        Vec3Copy(result, wp->forward);
    }
}

static void Actor_ClearPlayerMissRay_SP(const float *start, const float *origin,
    const float *mins, const float *maxs, float *forward)
{
    // The stock miss offset can still leave the final bullet ray inside the
    // player's collision bounds. Keep rays that already clear the player.
    float enterDistance = 0.0f, exitDistance = 1.0e30f;
    for (int i = 0; i < 3; ++i)
    {
        const float low = origin[i] + mins[i] - start[i];
        const float high = origin[i] + maxs[i] - start[i];
        if (fabsf(forward[i]) < 1.0e-6f)
        {
            if (low > 0.0f || high < 0.0f)
                return;
            continue;
        }
        const float a = low / forward[i], b = high / forward[i];
        enterDistance = fmaxf(enterDistance, fminf(a, b));
        exitDistance = fminf(exitDistance, fmaxf(a, b));
        if (enterDistance > exitDistance)
            return;
    }

    const float x = origin[0] + (mins[0] + maxs[0]) * 0.5f - start[0];
    const float y = origin[1] + (mins[1] + maxs[1]) * 0.5f - start[1];
    const float distance = sqrtf(x * x + y * y);
    if (distance <= 0.0f)
        return;
    const float dx = x / distance, dy = y / distance;
    const float halfX = (maxs[0] - mins[0]) * 0.5f;
    const float halfY = (maxs[1] - mins[1]) * 0.5f;
    const float closest = distance - fabsf(dx) * halfX - fabsf(dy) * halfY;
    if (closest <= 0.0f)
        return;

    // Use the same side of the player as the original miss. Clear the
    // projected bounds at their nearest depth so a diagonal ray also misses.
    const float side = copysignf((fabsf(dy) * halfX + fabsf(dx) * halfY + 1.0f) / closest,
        -dy * forward[0] + dx * forward[1]);
    const float horizontal = dx * forward[0] + dy * forward[1];
    if (horizontal <= 0.0f)
        return;
    const float elevation = forward[2] / horizontal;
    forward[0] = dx - dy * side;
    forward[1] = dy + dx * side;
    forward[2] = elevation;
    Actor_NormalizeShot_SP(forward, 0, 1, 2);
}

void __cdecl Actor_Shoot_SP(actor_s *self, float accuracyMod, const float *target, int fireEvent)
{
    if (self->lastShotTime == level.time)
        return;
    self->lastShotTime = level.time;
    gentity_s *ent = self->ent;
    const unsigned int weapon = G_GetWeaponIndexForName(SL_ConvertToString(self->weaponName, SCRIPTINSTANCE_SERVER));
    weaponParms wp;
    Actor_FillWeaponParms(self, &wp);
    Weapon_SetWeaponParamsWeapon(&wp, weapon);
    gentity_s *enemyEnt = Actor_GetTargetEntity(self);
    bool missedCampaignPlayer = false;
    if (target)
    {
        for (int i = 0; i != 3; ++i)
            wp.forward[i] = target[i] - wp.muzzleTrace[i];
        Actor_NormalizeShot_SP(wp.forward, 0, 2, 1);
    }
    else if (!enemyEnt)
        Vec3Copy(wp.gunForward, wp.forward);
    else if (enemyEnt->sentient)
    {
        Actor_BroadcastTeamEvent(self->sentient, AI_EV_NEW_ENEMY);
        const float accuracy = Actor_ShotAccuracy_SP(self, accuracyMod, &wp);
        const float random = G_random();
        const bool aimToHit = accuracy > random || Actor_SP_Ext(self)->perfectAim;
        if (wp.weapDef->weapType == WEAPTYPE_BULLET && G_CubaDebugEnabled_SP())
        {
            Com_Printf(15, "CUBA_SHOT time=%i attacker=%i target=%i weapon=%s chance=%.4f roll=%.4f "
                "perfect=%i aim_hit=%i graph=%.4f sight=%.4f attacker_team=%i target_team=%i\n", level.time, ent->s.number, enemyEnt->s.number,
                BG_WeaponName(weapon), accuracy, random, Actor_SP_Ext(self)->perfectAim, aimToHit,
                self->debugWeaponAccuracy, self->playerSightAccuracy,
                static_cast<int>(self->sentient->eTeam), static_cast<int>(enemyEnt->sentient->eTeam));
        }
        if (aimToHit)
            Actor_ShootHit_SP(self, accuracy, Actor_SP_Ext(self)->perfectAim, &wp);
        else
        {
            ++self->missCount;
            Actor_ShootMiss_SP(self->sentient->targetEnt.ent()->sentient, accuracy, &wp);
            missedCampaignPlayer = enemyEnt->client && !zombiemode->current.enabled
                && wp.weapDef->weapType == WEAPTYPE_BULLET;
        }
    }
    else
    {
        float centroid[3];
        G_EntityCentroid(enemyEnt, centroid);
        Actor_ShootNonSentient_SP(centroid, &wp);
    }
    Actor_ClampShotDirection_SP(&wp);
    if (missedCampaignPlayer)
    {
        const auto &bounds = enemyEnt->r;
        Actor_ClearPlayerMissRay_SP(wp.muzzleTrace, bounds.currentOrigin,
            bounds.mins, bounds.maxs, wp.forward);
    }
    if (!target && enemyEnt && enemyEnt->client && wp.weapDef->weapType == WEAPTYPE_BULLET && G_CubaDebugEnabled_SP())
    {
        const auto &bounds = enemyEnt->r;
        Com_Printf(15, "CUBA_SHOT_RAY time=%i attacker=%i target=%i start=(%.3f %.3f %.3f) dir=(%.6f %.6f %.6f) "
            "origin=(%.3f %.3f %.3f) mins=(%.1f %.1f %.1f) maxs=(%.1f %.1f %.1f)\n",
            level.time, ent->s.number, enemyEnt->s.number, wp.muzzleTrace[0], wp.muzzleTrace[1], wp.muzzleTrace[2],
            wp.forward[0], wp.forward[1], wp.forward[2], bounds.currentOrigin[0], bounds.currentOrigin[1],
            bounds.currentOrigin[2], bounds.mins[0], bounds.mins[1], bounds.mins[2],
            bounds.maxs[0], bounds.maxs[1], bounds.maxs[2]);
    }
    ent->s.weapon = static_cast<unsigned char>(weapon);
    if (wp.weapDef->weapType == WEAPTYPE_BULLET)
    {
        if (self->sentient->eTeam == TEAM_ALLIES && G_CubaDebugEnabled_SP())
        {
            Com_Printf(15, "CUBA_ALLY_SHOT time=%i attacker=%i target=%i weapon=%s explicit=%i\n",
                level.time, ent->s.number, enemyEnt ? enemyEnt->s.number : ENTITYNUM_NONE,
                BG_WeaponName(weapon), target != nullptr);
        }
        Bullet_Fire(ent, 0.0f, &wp, ent, level.time);
        G_AddEvent(ent, fireEvent ? EV_FIRE_WEAPON : EV_FIRE_WEAPON_LASTSHOT, 0);
    }
    else if (wp.weapDef->weapType == WEAPTYPE_PROJECTILE)
    {
        if (wp.weapDef->weapClass == WEAPCLASS_GRENADE)
            Weapon_GrenadeLauncher_Fire(ent, weapon, ent->s.weaponModel, &wp);
        else
            Weapon_RocketLauncher_Fire(ent, weapon, 0.0f, &wp, vec3_origin, enemyEnt, nullptr);
        G_AddEvent(ent, EV_FIRE_WEAPON, 0);
    }
    else if (wp.weapDef->weapType == WEAPTYPE_GAS)
    {
        Weapon_Flamethrower_Fire(ent, &wp);
        G_AddEvent(ent, EV_FIRE_WEAPON, 0);
    }
}


// ---------------------------------------------------------------- actor_senses.cpp

char __fastcall Actor_CanShoot_SP(actor_s *self, const float *point, const float *muzzle)
{
    const float dx = muzzle[0] - point[0];
    const float dz = muzzle[2] - point[2];
    const float dy = muzzle[1] - point[1];
    if ((dx * dx + dz * dz) + dy * dy > level.fFogOpaqueDistSqrd)
        return 0;
    trace_t trace = {};
    col_context_t context;
    G_TraceCapsule(&trace, muzzle, vec3_origin, vec3_origin, point,
        self->ent->s.number, 0x200C861, &context);
    if (trace.fraction == 1.0f)
        return 1;
    const unsigned int hit = Trace_GetEntityHitId(&trace);
    const unsigned int target = self->sentient->targetEnt.number;
    if (target && target - 1 == hit)
        return 1;
    const sentient_s *hitSentient = g_entities[hit].sentient;
    return hitSentient && hitSentient->eTeam != self->sentient->eTeam;
}


// ---------------------------------------------------------------- actor_events.cpp

static int Actor_ElapsedTime_SP(int now, int then)
{
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(then));
}

static int Actor_SelectSuppression_SP(const actor_s *self, const sentient_s *suppressor)
{
    for (int i = 0; i < 4; ++i)
        if (Actor_SP_Ext(self)->suppression[i].suppressor == suppressor)
            return i;
    int selected = 0;
    for (int i = 1; i < 4; ++i)
        if (Actor_SP_Ext(self)->suppression[i].time < Actor_SP_Ext(self)->suppression[selected].time)
            selected = i;
    return selected;
}

static bool Actor_CanSuppress_SP(actor_s *self)
{
    if (Actor_NearClaimNode(self, 32.0f))
        return true;
    pathnode_t *node = Sentient_NearestNode(self->sentient);
    return node && ((1u << (static_cast<unsigned int>(node->constant.type) & 31u)) & 0x83ffcu)
        && Actor_PointNearPoint(self->ent->r.currentOrigin, node->constant.vOrigin, 32.0f);
}

static void Actor_BulletWhizby_SP(actor_s *self, sentient_s *suppressor, const float *start, const float *end, const float *closest)
{
    Scr_AddVector(const_cast<float *>(closest), SCRIPTINSTANCE_SERVER);
    Scr_AddVector(const_cast<float *>(end), SCRIPTINSTANCE_SERVER);
    Scr_AddVector(const_cast<float *>(start), SCRIPTINSTANCE_SERVER);
    Scr_AddEntity(suppressor->ent, SCRIPTINSTANCE_SERVER);
    Scr_Notify(self->ent, scr_const.bulletwhizby, 4u);
}

static void Actor_LinePoint_SP(const float *point, const float *start, const float *end, float *out)
{
    const float dx = end[0] - start[0];
    const float dy = end[1] - start[1];
    const float dz = end[2] - start[2];
    const float length = (dx * dx + dz * dz) + dy * dy;
    if (length == 0.0f)
    {
        Vec3Copy(start, out);
        return;
    }
    const float scale = (((point[0] - start[0]) * dx + (point[2] - start[2]) * dz)
        + (point[1] - start[1]) * dy) / length;
    out[0] = dx * scale + start[0];
    out[1] = dy * scale + start[1];
    out[2] = dz * scale + start[2];
}

void Actor_Suppress_SP(actor_s *self, sentient_s *suppressor, const float *start, const float *end, const float *closest)
{
    if (self->sentient->eTeam == suppressor->eTeam)
    {
        if (self->ignoreSuppression)
            return;
        if (!suppressor->ent->client)
        {
            if (Actor_IsMoving(suppressor->ent->actor))
                return;
            const float z = start[2] - self->ent->r.currentOrigin[2];
            const float x = start[0] - self->ent->r.currentOrigin[0];
            const float y = start[1] - self->ent->r.currentOrigin[1];
            const float distance = (z * z + x * x) + y * y;
            const float limit = ai_friendlySuppressionDist->current.value;
            if (distance > limit * limit)
                return;
        }
    }
    else
    {
        float meter = self->suppressionMeter + 0.15f;
        if (1.0f - meter < 0.0f)
            meter = 1.0f;
        self->suppressionMeter = meter;
        if (!Actor_CanSuppress_SP(self))
        {
            Actor_BulletWhizby_SP(self, suppressor, start, end, closest);
            return;
        }
    }
    actor_suppression_s &record = Actor_SP_Ext(self)->suppression[Actor_SelectSuppression_SP(self, suppressor)];
    record.time = level.time;
    record.suppressor = suppressor;
    float x = start[1] - end[1];
    float y = end[0] - start[0];
    float distance = start[1] * y + start[0] * x;
    if (self->ent->r.currentOrigin[1] * y + self->ent->r.currentOrigin[0] * x > distance)
    {
        x = -x;
        y = -y;
        distance = -distance;
    }
    record.normal[0] = x;
    record.normal[1] = y;
    record.dist = distance;
    if (self->sentient->eTeam == suppressor->eTeam)
    {
        record.friendly = 1;
        if (self->eState[self->stateLevel] == AIS_EXPOSED && Actor_HasPath(self))
        {
            float point[3];
            Actor_LinePoint_SP(self->ent->r.currentOrigin, start, end, point);
            const float dx = point[0] - self->ent->r.currentOrigin[0];
            const float dy = point[1] - self->ent->r.currentOrigin[1];
            if (self->Path.lookaheadDir[1] * dy + self->Path.lookaheadDir[0] * dx > 0.0f)
                Actor_ClearPath(self);
        }
        return;
    }
    if (self->ignoreSuppression)
    {
        Actor_BulletWhizby_SP(self, suppressor, start, end, closest);
        return;
    }
    record.friendly = 0;
    if (!self->suppressionStartTime)
        self->suppressionStartTime = level.time;
    Scr_AddEntity(suppressor->ent, SCRIPTINSTANCE_SERVER);
    Scr_Notify(self->ent, scr_const.suppression, 1u);
}

void Actor_UpdateSuppression_SP(actor_s *self)
{
    const bool wasSuppressed = self->suppressionStartTime > 0;
    float meter = self->ignoreSuppression ? 0.0f : self->suppressionMeter - 0.01f;
    if (-meter >= 0.0f)
        meter = 0.0f;
    self->suppressionMeter = meter;
    bool remainsSuppressed = false;
    int now = level.time;
    for (int i = 0; i < 4; ++i)
    {
        actor_suppression_s &record = Actor_SP_Ext(self)->suppression[i];
        if (record.time <= 0)
            continue;
        const int duration = record.friendly ? ai_friendlyFireBlockDuration->current.integer
            : self->ignoreSuppression ? 0 : self->suppressionDuration;
        if (Actor_ElapsedTime_SP(now, record.time) >= duration)
        {
            record.time = 0;
            record.suppressor = NULL;
            record.friendly = 0;
            if (i != 3)
                now = level.time;
        }
        else if (!record.friendly)
            remainsSuppressed = true;
    }
    if (!remainsSuppressed)
    {
        if (wasSuppressed)
            Scr_Notify(self->ent, scr_const.suppression_end, 0u);
        self->suppressionStartTime = 0;
    }
}

void Actor_ClearSuppressionFrom_SP(actor_s *self, sentient_s *other)
{
    const bool wasSuppressed = self->suppressionStartTime > 0;
    bool remainsSuppressed = false;
    for (actor_suppression_s &record : Actor_SP_Ext(self)->suppression)
    {
        if (record.suppressor == other)
        {
            record.time = 0;
            record.suppressor = NULL;
            record.friendly = 0;
        }
        else if (record.time > 0 && !record.friendly)
            remainsSuppressed = true;
    }
    if (!remainsSuppressed)
    {
        if (wasSuppressed)
            Scr_Notify(self->ent, scr_const.suppression_end, 0u);
        self->suppressionStartTime = 0;
    }
}

int Actor_GetSuppressionPlanes_SP(const actor_s *self, float (*normal)[2], float *dist)
{
    int count = 0;
    for (const actor_suppression_s &record : Actor_SP_Ext(self)->suppression)
    {
        if (record.time != 0)
        {
            normal[count][0] = record.normal[0];
            normal[count][1] = record.normal[1];
            dist[count++] = record.dist;
        }
    }
    return count;
}

bool Actor_HasActiveSuppression_SP(const actor_s *self)
{
    if ( self->suppressionStartTime > 0 )
        return true;
    for ( const actor_suppression_s &entry : Actor_SP_Ext(self)->suppression )
        if ( entry.time )
            return true;
    return false;
}

void __fastcall Actor_StateReact_SP(actor_s *, gentity_s *, const float *)
{
}

bool Actor_UsingCoverAnim_SP(const actor_s *self)
{
    const AnimScriptList &human = *Actor_SP_GetAnimScriptStorage(AI_SPECIES_HUMAN);
    const scr_animscript_t *script = self->pAnimScriptFunc;
    return script == &human.cover_left || script == &human.cover_right
        || script == &human.cover_stand || script == &human.cover_crouch
        || script == &human.cover_wide_left || script == &human.cover_wide_right
        || script == &g_actorSpCoverPillar;
}

void __cdecl Actor_React_SP(gentity_s *self, gentity_s *originator, const float *closest)
{
    actor_s *actor = self->actor;
    Vec3Copy(closest, Actor_SP_Ext(actor)->reactOrigin);
    Scr_SetStringFromCharString(&actor->damageWeapon, const_cast<char *>(BG_WeaponName(originator ? originator->s.weapon : 0)), SCRIPTINSTANCE_SERVER);
    if ( actor->species != AI_SPECIES_HUMAN )
        return;
    if ( actor->eState[actor->stateLevel] == AIS_GRENADE_RESPONSE ) // the table's pfnReact column, which ai_funcs_t has no room for
        Actor_Grenade_React_SP(actor, originator, closest);
    else if ( actor->eState[actor->stateLevel] )
        Actor_StateReact_SP(actor, originator, closest);
    self->sentient->lastAttacker.setEnt(originator);
    if (originator->sentient)
        Actor_WasAttackedBy(actor, originator->sentient);
    if (!actor->sentient->syncedMeleeEnt.isDefined() && Actor_SP_Ext(actor)->allowReact
        && actor->eState[actor->stateLevel] != AIS_DEATH
        && actor->eState[actor->stateLevel] != AIS_REACT && !Actor_UsingCoverAnim_SP(actor))
    {
        const unsigned short thread = Scr_ExecEntThread(self, g_scr_data_sp.actorShouldReact, 0u);
        Scr_FreeThread(thread, SCRIPTINSTANCE_SERVER);
    }
}

static void Actor_AnimReact_SP(actor_s *self)
{
    Actor_SetAnimScript(self, &g_animScriptTable[self->species]->react, AI_MOVE_STOP,
        AI_ANIM_USE_BOTH_DELTAS, AI_ANIM_FUNCTION_REACT);
    self->bUseGoalWeight = false;
}

bool __fastcall Actor_React_Start_SP(actor_s *self, ai_state_t)
{
    Actor_SP_Ext(self)->iReactTime = level.time;
    Actor_ClearPath(self);
    Actor_AnimReact_SP(self);
    Scr_Notify(self->ent, scr_const.react, 0u);
    return true;
}

void __fastcall Actor_React_Finish_SP(actor_s *self, ai_state_t)
{
    if (self->sentient->lastAttacker.isDefined())
    {
        Actor_BroadcastTeamEvent(self->sentient, AI_EV_REACT);
        self->sentient->lastAttacker.setEnt(NULL);
    }
}

actor_think_result_t __fastcall Actor_React_Think_SP(actor_s *self)
{
    self->pszDebugInfo = "react";
    if (level.time > Actor_SP_Ext(self)->iReactTime && !Actor_IsAnimScriptAlive(self))
    {
        Actor_PopState(self);
        return ACTOR_THINK_REPEAT;
    }
    if (self->sentient->lastAttacker.isDefined() && Actor_ElapsedTime_SP(level.time, Actor_SP_Ext(self)->iReactTime) >= 500)
    {
        Actor_BroadcastTeamEvent(self->sentient, AI_EV_REACT);
        self->sentient->lastAttacker.setEnt(NULL);
    }
    Actor_PreThink(self);
    Actor_SetOrientMode(self, AI_ORIENT_DONT_CHANGE);
    Actor_AnimReact_SP(self);
    Actor_PostThink(self);
    return ACTOR_THINK_DONE;
}

void Actor_ReceiveBadPlaceEvent_SP(actor_s *self, float awareness, ai_badplace_t badplace)
{
    if (self->flashBanged)
        return;
    const int random = G_rand();
    volatile float threshold = awareness * 32767.0f;
    if (static_cast<float>(random) > threshold)
        return;
    self->aiBadPlace = badplace;
}

void Actor_BroadcastArcEvent_SP(gentity_s *originator, ai_event_t event, int teamflags,
    float *origin, float radius, float angle0, float angle1, float halfheight)
{
    if (angle0 == angle1)
        return;
    if (!teamflags)
    {
        if (!originator->sentient)
            return;
        const team_t enemyTeam = Sentient_EnemyTeam(originator->sentient->eTeam);
        if (!enemyTeam)
            return;
        teamflags = 1 << enemyTeam;
    }
    for (actor_s *actor = Actor_FirstActor(teamflags); actor; actor = Actor_NextActor(actor, teamflags))
    {
        if (Actor_IsInsideArc(actor, origin, radius, angle0, angle1, halfheight))
        {
            if (event == AI_EV_BADPLACE_ARC)
                Actor_ReceiveBadPlaceEvent_SP(actor, actor->badPlaceAwareness, AI_BADPLACE_NORMAL);
            else if (event == AI_EV_REALLY_BADPLACE_ARC)
                Actor_ReceiveBadPlaceEvent_SP(actor, actor->badPlaceAwareness, AI_BADPLACE_REALLYBAD);
        }
    }
    for (int listener = Actor_EventListener_First(event, teamflags); listener >= 0;
        listener = Actor_EventListener_Next(listener, event, teamflags))
    {
        gentity_s *ent = Actor_EventListener_GetEntity(listener);
        if (IsPosInsideArc(ent->r.currentOrigin, 0.0f, origin, radius, angle0, angle1, halfheight))
            Actor_EventListener_NotifyToListener(ent, originator, event, origin);
    }
}

static float Actor_VolumeDistanceSquared_SP(const float *point, const float *origin)
{
    volatile float dx = point[0] - origin[0];
    volatile float dz = point[2] - origin[2];
    volatile float dy = point[1] - origin[1];
    volatile float xx = dx * dx;
    volatile float zz = dz * dz;
    volatile float yy = dy * dy;
    volatile float xz = xx + zz;
    return xz + yy;
}

void Actor_BroadcastVolumeEvent_SP(gentity_s *originator, ai_event_t event, int teamflags,
    gentity_s *volume, float radius)
{
    if (!teamflags)
    {
        if (!originator->sentient)
            return;
        const team_t enemyTeam = Sentient_EnemyTeam(originator->sentient->eTeam);
        if (!enemyTeam)
            return;
        teamflags = 1 << enemyTeam;
    }
    volatile float radiusSquared = radius * radius;
    for (actor_s *actor = Actor_FirstActor(teamflags); actor; actor = Actor_NextActor(actor, teamflags))
    {
        float *point = actor->ent->r.currentOrigin;
        if (Actor_VolumeDistanceSquared_SP(point, volume->r.currentOrigin) < radiusSquared &&
            SV_EntityContact(point, point, volume))
        {
            if (event == AI_EV_BADPLACE_VOLUME)
                Actor_ReceiveBadPlaceEvent_SP(actor, actor->badPlaceAwareness, AI_BADPLACE_NORMAL);
        }
    }
    for (int listener = Actor_EventListener_First(event, teamflags); listener >= 0;
        listener = Actor_EventListener_Next(listener, event, teamflags))
    {
        gentity_s *ent = Actor_EventListener_GetEntity(listener);
        float *point = ent->r.currentOrigin;
        if (Actor_VolumeDistanceSquared_SP(point, volume->r.currentOrigin) < radiusSquared &&
            SV_EntityContact(point, point, volume))
            Actor_EventListener_NotifyToListener(ent, originator, event, volume->r.currentOrigin);
    }
}


// ---------------------------------------------------------------- actor_navigation.cpp

static int Path_AStarAway_SP(path_t *path, team_t team, const float *start,
    pathnode_t *from, const float *goal, int includeGoal, int negotiation,
    PathAwayInfo_SP *info, int ignoreBadPlaces)
{
    if ( goal )
        Vec3Copy(goal, g_pathAttemptGoalPos);
    else
        Vec3Clear(g_pathAttemptGoalPos);
    pathnode_t top;
    from->transient.iSearchFrame = ++level.iSearchFrame;
    from->transient.pParent = &top;
    from->transient.pNextOpen = NULL;
    from->transient.pPrevOpen = &top;
    from->transient.fCost = 0.0f;
    top.transient.pNextOpen = from;
    while ( top.transient.pNextOpen )
    {
        pathnode_t *current = top.transient.pNextOpen;
        const float x = current->constant.vOrigin[0] - info->origin[0];
        const float y = current->constant.vOrigin[1] - info->origin[1];
        const float z = current->constant.vOrigin[2] - info->origin[2];
        const float distanceSq = (y * y + x * x) + z * z;
        if ( distanceSq >= info->radiusSq )
        {
            if ( !path )
                return 1;
            return Path_GeneratePath(path, team, start, goal, from, current,
                includeGoal, negotiation);
        }
        if ( distanceSq > info->bestDistSq )
        {
            info->bestDistSq = distanceSq;
            info->bestNode = current;
        }
        top.transient.pNextOpen = current->transient.pNextOpen;
        if ( top.transient.pNextOpen )
            top.transient.pNextOpen->transient.pPrevOpen = &top;
        for ( int i = 0; i < current->dynamic.wLinkCount; ++i )
        {
            const pathlink_s *link = &current->constant.Links[i];
            if ( !ignoreBadPlaces && link->ubBadPlaceCount[team] )
                continue;
            pathnode_t *successor = Path_ConvertIndexToNode(link->nodeNum);
            int plane = 0;
            for ( ; plane < info->planes; ++plane )
                if ( successor->constant.vOrigin[0] * info->normal[plane][0]
                    + successor->constant.vOrigin[1] * info->normal[plane][1]
                    > info->dist[plane] )
                    break;
            if ( plane != info->planes )
                continue;
            if ( current->constant.type == NODE_NEGOTIATION_BEGIN
                && successor->constant.type == NODE_NEGOTIATION_END
                && (current->dynamic.wOverlapCount || successor->dynamic.wOverlapCount) )
                continue;
            const float cost = link->fDist + current->transient.fCost;
            if ( successor->transient.iSearchFrame == level.iSearchFrame )
            {
                if ( cost >= successor->transient.fCost )
                    continue;
                if ( successor->transient.pPrevOpen )
                {
                    successor->transient.pPrevOpen->transient.pNextOpen = successor->transient.pNextOpen;
                    if ( successor->transient.pNextOpen )
                        successor->transient.pNextOpen->transient.pPrevOpen = successor->transient.pPrevOpen;
                }
            }
            else
            {
                successor->transient.iSearchFrame = level.iSearchFrame;
                const float sx = successor->constant.vOrigin[0] - info->origin[0];
                const float sy = successor->constant.vOrigin[1] - info->origin[1];
                const float sz = successor->constant.vOrigin[2] - info->origin[2];
                const float length = sqrtf((sx * sx + sz * sz) + sy * sy);
                successor->transient.fHeuristic = info->radius - length;
            }
            successor->transient.pParent = current;
            successor->transient.fCost = cost;
            const float total = successor->transient.fHeuristic + cost;
            pathnode_t *insert = &top;
            while ( insert->transient.pNextOpen )
            {
                pathnode_t *next = insert->transient.pNextOpen;
                if ( next->transient.fHeuristic + next->transient.fCost >= total )
                    break;
                insert = next;
            }
            successor->transient.pPrevOpen = insert;
            successor->transient.pNextOpen = insert->transient.pNextOpen;
            insert->transient.pNextOpen = successor;
            if ( successor->transient.pNextOpen )
                successor->transient.pNextOpen->transient.pPrevOpen = successor;
        }
        current->transient.pPrevOpen = NULL;
    }
    return 0;
}

static int Path_FindAwayFrom_SP(path_t *path, team_t team, const float *start,
    pathnode_t *from, const float *danger, float radius, float (*normal)[2],
    float *dist, int planes, int negotiation, bool escape)
{
    PathAwayInfo_SP info;
    Vec3Copy(danger, info.origin);
    info.radius = radius;
    info.radiusSq = radius * radius;
    info.bestDistSq = -1.0f;
    info.bestNode = NULL;
    info.planes = planes;
    info.normal = normal;
    info.dist = dist;
    if ( escape )
    {
        const float x = danger[0] - start[0];
        const float y = danger[1] - start[1];
        const float z = danger[2] - start[2];
        info.startDistSq = (x * x + z * z) + y * y;
    }
    for ( int i = 0; i < planes; ++i )
        if ( from->constant.vOrigin[0] * normal[i][0]
            + from->constant.vOrigin[1] * normal[i][1] > dist[i] )
            return 0;
    if ( Path_AStarAway_SP(path, team, start, from, NULL, 0, negotiation, &info, 0) )
        return 1;
    if ( info.bestNode == from )
        return 0;
    if ( !escape && Path_NodesVisible(info.bestNode, from) )
        return 0;
    if ( !path )
        return 1;
    return Path_GeneratePath(path, team, start, NULL, from, info.bestNode, 0, negotiation);
}

int Path_FindAwayNotCrossPlanes_SP(path_t *path, team_t team, const float *start,
    const float *danger, float radius, float (*normal)[2], float *dist,
    int planes, int negotiation)
{
    pathsort_t nodes[64];
    int count;
    pathnode_t *from = Path_NearestNodeNotCrossPlanes(start, nodes, -2, 192.0f,
        normal, dist, planes, &count, 64, NEAREST_NODE_DO_HEIGHT_CHECK);
    if ( !from )
        return 0;
    return Path_FindAwayFrom_SP(path, team, start, from, danger, radius,
        normal, dist, planes, negotiation, false);
}

int Path_FindEscape_SP(path_t *path, team_t team, const float *start,
    const float *danger, float radius, int negotiation)
{
    pathsort_t nodes[64];
    int count;
    pathnode_t *from = Path_NearestNode(start, nodes, -2, 192.0f,
        &count, 64, NEAREST_NODE_DO_HEIGHT_CHECK);
    if ( !from )
        return 0;
    return Path_FindAwayFrom_SP(path, team, start, from, danger, radius,
        NULL, NULL, 0, negotiation, true);
}


// ---------------------------------------------------------------- actor_exposed.cpp

// Retail 0x005A29F0: is the goal position inside any active bad place?
static bool Actor_IsGoalInAnyBadPlace_SP(const float *pos)
{
    for ( unsigned int i = 0; i < 0x100; ++i )
    {
        const badplace_t *bp = &g_badplaces[i];
        switch ( bp->type )
        {
        case 1u:
        case 3u:
        case 4u:
            if ( IsPosInsideArc(
                     pos,
                     15.0f,
                     bp->parms.arc.origin,
                     bp->parms.arc.radius,
                     bp->parms.arc.angle0,
                     bp->parms.arc.angle1,
                     bp->parms.arc.halfheight) )
                return true;
            break;
        case 2u:
            if ( SV_EntityContact(pos, pos, bp->parms.brush.volume) )
                return true;
            break;
        default:
            break;
        }
    }
    return false;
}

// Retail 0x007CF300: claimed node has a visibility link to the enemy's node.
static bool Actor_ClaimedNodeSeesEnemyNode_SP(actor_s *self)
{
    pathnode_t *claimed = self->sentient->pClaimedNode;
    if ( !claimed )
        return false;
    pathnode_t *enemyNode = Sentient_NearestNode(Actor_GetTargetSentient(self));
    return enemyNode && Path_NodesVisible(claimed, enemyNode);
}

// Retail 0x0050DE30: enemy position known within the last 10 seconds.
bool Actor_EnemyPosRecentlyKnown_SP(actor_s *self, int hadPath)
{
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( !enemy )
        return false;
    if ( !hadPath && Actor_ClaimedNodeSeesEnemyNode_SP(self) )
        return true;
    const int t = self->sentientInfo[enemy - level.sentients].lastKnownPosTime;
    return t && level.time - t < 10000;
}

// Retail 0x0061C020: enemy seen within the last 10 seconds.
static bool Actor_EnemyRecentlyVisible_SP(actor_s *self, int checkNode)
{
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( !enemy )
        return Actor_CanSeeEntityEx(self, Actor_GetTargetEntity(self), self->fovDot, self->fMaxSightDistSqrd) != 0;
    if ( checkNode && Actor_ClaimedNodeSeesEnemyNode_SP(self) )
        return true;
    const int t = self->sentientInfo[enemy - level.sentients].VisCache.iLastVisTime;
    return t && level.time - t < 10000;
}

// Retail 0x007BB6A0: is the enemy within pathEnemyLookahead (plus 256 when we
// had no path) of the actor or of the next pathEnemyFightDist of path.
static bool Actor_IsEnemyAlongPath_SP(actor_s *self, const float *enemyPos, const float *lookaheadPos, int hadPath)
{
    const path_t *path = &self->Path;
    float range = self->pathEnemyLookahead;
    if ( !hadPath )
        range += 256.0f;
    const float rangeSq = range * range;

    float dx = enemyPos[0] - self->ent->r.currentOrigin[0];
    float dy = enemyPos[1] - self->ent->r.currentOrigin[1];
    if ( dx * dx + dy * dy < rangeSq )
        return true;

    dx = lookaheadPos[0] - enemyPos[0];
    dy = lookaheadPos[1] - enemyPos[1];
    float along = path->lookaheadDir[0] * dx + path->lookaheadDir[1] * dy;
    if ( along < path->fLookaheadDist )
    {
        float distSq;
        if ( along > 0.0f )
        {
            distSq = path->lookaheadDir[1] * dx - path->lookaheadDir[0] * dy;
            distSq *= distSq;
        }
        else
        {
            distSq = dx * dx + dy * dy;
        }
        if ( distSq < rangeSq )
            return true;
    }

    int i = path->lookaheadNextNode;
    const pathpoint_t *pt = &path->pts[i];
    dx = pt->vOrigPoint[0] - enemyPos[0];
    dy = pt->vOrigPoint[1] - enemyPos[1];
    along = pt->fDir2D[0] * dx + pt->fDir2D[1] * dy;
    if ( along < path->fLookaheadDistToNextNode )
    {
        float distSq;
        if ( along > 0.0f )
        {
            distSq = pt->fDir2D[1] * dx - pt->fDir2D[0] * dy;
            distSq *= distSq;
        }
        else
        {
            distSq = dx * dx + dy * dy;
        }
        if ( distSq < rangeSq )
            return true;
    }

    float total = path->fLookaheadDistToNextNode + path->fLookaheadDist;
    while ( total < self->pathEnemyFightDist && --i >= 0 )
    {
        pt = &path->pts[i];
        dx = pt->vOrigPoint[0] - enemyPos[0];
        dy = pt->vOrigPoint[1] - enemyPos[1];
        along = pt->fDir2D[0] * dx + pt->fDir2D[1] * dy;
        if ( along < pt->fOrigLength )
        {
            float distSq;
            if ( along > 0.0f )
            {
                distSq = pt->fDir2D[1] * dx - pt->fDir2D[0] * dy;
                distSq *= distSq;
            }
            else
            {
                distSq = dx * dx + dy * dy;
            }
            if ( distSq < rangeSq )
                return true;
        }
        total += pt->fOrigLength;
    }
    return false;
}

// Retail 0x007BD830: decide whether the enemy is close enough to the path
// that the actor should stop following it (true => caller clears the path).
// May switch the code goal to the enemy (useEnemyGoal).
static bool Actor_CheckStopForEnemy_SP(actor_s *self, bool enemyKnown, pathnode_t *node, int hadPath)
{
    gentity_s *enemyEnt = Actor_GetTargetEntity(self);
    sentient_s *enemy = enemyEnt ? enemyEnt->sentient : NULL;
    if ( !enemy )
        return false;
    if ( !Actor_HasPath(self) )
        return false;

    // Retail 0x007BB620: enemy inside pathEnemyFightDist / goal height.
    const float *enemyPos = enemy->ent->r.currentOrigin;
    const float *myPos = self->ent->r.currentOrigin;
    {
        const float ex = enemyPos[0] - myPos[0];
        const float ey = enemyPos[1] - myPos[1];
        if ( ex * ex + ey * ey >= self->pathEnemyFightDist * self->pathEnemyFightDist )
            return false;
        if ( fabsf(enemyPos[2] - myPos[2]) > self->codeGoal.height )
            return false;
    }
    if ( node && Actor_PointNearNode(myPos, node) )
        return false;
    // Retail 0x00555B90: within 30 units (80 vertical) of the arrival pos.
    if ( self->arrivalInfo.animscriptOverrideRunTo
        && Actor_PointNearPoint(myPos, self->arrivalInfo.animscriptOverrideRunToPos, 30.0f) )
        return false;
    if ( !Actor_CanSeeEnemy(self) )
        return false;

    const path_t *path = &self->Path;
    float lookaheadPos[2];
    lookaheadPos[0] = path->lookaheadDir[0] * path->fLookaheadDist + myPos[0];
    lookaheadPos[1] = path->lookaheadDir[1] * path->fLookaheadDist + myPos[1];
    const float dx = lookaheadPos[0] - enemyPos[0];
    const float dy = lookaheadPos[1] - enemyPos[1];
    if ( path->lookaheadDir[1] * dy + path->lookaheadDir[0] * dx > 0.0f
        && path->fLookaheadDist * path->fLookaheadDist > dy * dy + dx * dx )
    {
        if ( enemyKnown && !self->useEnemyGoal )
        {
            self->useEnemyGoal = true;
            Actor_UpdateGoalPos(self);
        }
        return true;
    }

    if ( Actor_PointAtGoal(myPos, &self->codeGoal) && Actor_CanSeeEnemy(self) )
    {
        if ( !node )
            return true;
        const float nx = node->constant.vOrigin[0] - enemyPos[0];
        const float ny = node->constant.vOrigin[1] - enemyPos[1];
        if ( Path_DistanceGreaterThan(&self->Path, sqrtf(nx * nx + ny * ny)) )
            return true;
    }

    if ( !enemyKnown
        || self->useEnemyGoal
        || Actor_PointAtGoal(myPos, &self->codeGoal)
        || !Actor_IsEnemyAlongPath_SP(self, enemyPos, lookaheadPos, hadPath) )
    {
        return false;
    }

    self->useEnemyGoal = true;
    Actor_UpdateGoalPos(self);
    pathnode_t *claimed = self->sentient->pClaimedNode;
    if ( claimed && Actor_PointAtGoal(claimed->constant.vOrigin, &self->codeGoal) )
        return node != claimed;
    if ( node && Actor_PointAtGoal(node->constant.vOrigin, &self->codeGoal) )
        return false;
    return true;
}

void G_RegisterHumanCoverDvars_SP()
{
    ai_showSuppression = _Dvar_RegisterInt("ai_showSuppression", -1, -1, 1023, 0x80u, "");
    ai_coverScore_coverType = _Dvar_RegisterFloat("ai_coverScore_coverType", 2.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_distance = _Dvar_RegisterFloat("ai_coverScore_distance", 16.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_engagement = _Dvar_RegisterFloat("ai_coverScore_engagement", 4.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_nodeAngle = _Dvar_RegisterFloat("ai_coverScore_nodeAngle", 4.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_playerLos = _Dvar_RegisterFloat("ai_coverScore_playerLos", 8.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_priority = _Dvar_RegisterFloat("ai_coverScore_priority", 8.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_targetDir = _Dvar_RegisterFloat("ai_coverScore_targetDir", 4.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_visibility = _Dvar_RegisterFloat("ai_coverScore_visibility", 8.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverScore_flanking = _Dvar_RegisterFloat("ai_coverScore_flanking", 0.0f, 0.0f, 50.0f, 0x2080u, "");
    ai_coverFlankMaxAngle = _Dvar_RegisterFloat("ai_coverFlankMaxAngle", 70.0f, 0.0f, 360.0f, 0x80u, "");
    ai_coverFlankDistToCover = _Dvar_RegisterFloat("ai_coverFlankDistToCover", 180.0f, 0.0f, 360.0f, 0x80u, "");
    ai_coverFlankCheckRad = _Dvar_RegisterFloat("ai_coverFlankCheckRad", 6.0f, 0.0f, 60.0f, 0x80u, "");
}

static float Actor_Human_CoverDistance_SP(actor_s *self, const pathnode_t *node)
{
    const float dx = self->ent->r.currentOrigin[0] - node->constant.vOrigin[0];
    const float dy = self->ent->r.currentOrigin[1] - node->constant.vOrigin[1];
    const float dz = self->ent->r.currentOrigin[2] - node->constant.vOrigin[2];
    const float distanceSq = (dz * dz + dx * dx) + dy * dy;
    const float maximum = distanceSq - 1440000.0f >= 0.0f ? 1440000.0f : distanceSq;
    const float clamped = -distanceSq >= 0.0f ? 0.0f : maximum;
    return (1.0f - clamped * 6.944444521650439e-7f) * ai_coverScore_distance->current.value;
}

static float Actor_Human_CoverEngagement_SP(actor_s *self, const pathnode_t *node)
{
    const gentity_s *target = Actor_GetTargetEntity(self);
    if ( !target )
        return 0.0f;
    const float dx = target->r.currentOrigin[0] - node->constant.vOrigin[0];
    const float dy = target->r.currentOrigin[1] - node->constant.vOrigin[1];
    const float dz = target->r.currentOrigin[2] - node->constant.vOrigin[2];
    const float distance = std::sqrt((dx * dx + dz * dz) + dy * dy);
    if ( Actor_SP_Ext(self)->engageMinFalloffDist > distance || distance > Actor_SP_Ext(self)->engageMaxFalloffDist )
        return 0.0f;
    if ( Actor_SP_Ext(self)->engageMinDist > distance )
        return 1.0f - (Actor_SP_Ext(self)->engageMinDist - distance) / (Actor_SP_Ext(self)->engageMinDist - Actor_SP_Ext(self)->engageMinFalloffDist);
    if ( distance > Actor_SP_Ext(self)->engageMaxDist )
        return (Actor_SP_Ext(self)->engageMaxFalloffDist - distance) / (Actor_SP_Ext(self)->engageMaxFalloffDist - Actor_SP_Ext(self)->engageMaxDist);
    return 1.0f;
}

static float Actor_Human_CoverNodeAngle_SP(actor_s *self, const pathnode_t *node)
{
    const bool enabled = self->potentialThreat.isEnabled;
    float potential[2];
    if ( enabled )
    {
        potential[0] = self->potentialThreat.direction[0];
        potential[1] = self->potentialThreat.direction[1];
    }
    float angles[7];
    Actor_Human_NodeAngles_SP(node, angles);
    const gentity_s *target = Actor_GetTargetEntity(self);
    if ( target && (Actor_CanSeeEnemy(self) || !enabled) )
        return Actor_Human_NodeFacingPoint_SP(target->r.currentOrigin, node, angles) ? 1.0f : 0.0f;
    if ( !enabled )
        return 0.0f;
    const float point[3] = {
        node->constant.vOrigin[0] + potential[0],
        node->constant.vOrigin[1] + potential[1],
        node->constant.vOrigin[2]
    };
    return Actor_Human_NodeFacingPoint_SP(point, node, angles) ? 1.0f : 0.0f;
}

static float Actor_Human_CoverTargetDirection_SP(actor_s *self, const pathnode_t *node)
{
    const gentity_s *target = Actor_GetTargetEntity(self);
    if ( !target )
        return 0.0f;
    if ( Actor_PointNearNode(self->ent->r.currentOrigin, node) )
        return 1.0f;
    float dx = target->r.currentOrigin[0] - node->constant.vOrigin[0];
    float dy = target->r.currentOrigin[1] - node->constant.vOrigin[1];
    float length = std::sqrt(dx * dx + dy * dy);
    if ( -length >= 0.0f )
        length = 1.0f;
    const float inverse = 1.0f / length;
    dx *= inverse;
    dy *= inverse;
    float nx = node->constant.vOrigin[0] - self->ent->r.currentOrigin[0];
    float ny = node->constant.vOrigin[1] - self->ent->r.currentOrigin[1];
    length = std::sqrt(ny * ny + nx * nx);
    if ( -length >= 0.0f )
        length = 1.0f;
    const float inverseNode = 1.0f / length;
    return (((ny * inverseNode) * dy + (nx * inverseNode) * dx) + 1.0f) * 0.5f;
}

static bool Actor_Human_FlankTrace_SP(const float *start, const float *end, float angle, float distance, float radius)
{
    col_context_t context;
    const float dx = end[0] - start[0];
    const float dy = end[1] - start[1];
    const float dz = end[2] - start[2];
    const float length = std::sqrt((dy * dy + dx * dx) + dz * dz);
    if ( !(length > 0.1f) )
        return false;
    const float inverse = 1.0f / length;
    const float direction[3] = { dx * inverse, dy * inverse, dz * inverse };
    if ( distance - length >= 0.0f )
        distance = length;
    const float from[3] = { start[0], start[1], start[2] + s_coverFlankTraceHeight };
    const float to[3] = {
        direction[0] * distance + start[0], direction[1] * distance + start[1],
        direction[2] * distance + start[2] + s_coverFlankTraceHeight
    };
    const float mins[3] = { -radius, -radius, -radius };
    const float maxs[3] = { radius, radius, radius };
    trace_t trace;
    G_TraceCapsule(&trace, from, mins, maxs, to, 1023, 1, &context);
    if ( !(1.0f > trace.fraction) )
        return false;
    const float nx = trace.normal.vec.v[0];
    const float ny = trace.normal.vec.v[1];
    const float nz = trace.normal.vec.v[2];
    const float normalSq = (ny * ny + nz * nz) + nx * nx;
    if ( !(normalSq > 0.0f) )
        return true;
    const float dot = -((ny * direction[1] + nz * direction[2]) + nx * direction[0]);
    const float radians = angle * 0.01745329238474369f;
    return dot > static_cast<float>(std::cos(static_cast<double>(radians)));
}

static float Actor_Human_CoverFlanking_SP(actor_s *self, const pathnode_t *node)
{
    const gentity_s *target = Actor_GetTargetEntity(self);
    if ( !target )
        return 0.0f;
    return Actor_Human_FlankTrace_SP(target->r.currentOrigin, node->constant.vOrigin,
        ai_coverFlankMaxAngle->current.value, ai_coverFlankDistToCover->current.value,
        ai_coverFlankCheckRad->current.value) ? 0.0f : 1.0f;
}

static float Actor_Human_CoverScore_SP(actor_s *self, const pathnode_t *node)
{
    const float nodeAngle = Actor_Human_CoverNodeAngle_SP(self, node);
    const float distance = Actor_Human_CoverDistance_SP(self, node);
    const float engagement = Actor_Human_CoverEngagement_SP(self, node);
    float score = ai_coverScore_engagement->current.value * engagement + distance;
    sentient_s *enemy = Actor_GetTargetSentient(self);
    pathnode_t *enemyNode = enemy ? Sentient_NearestNode(enemy) : NULL;
    const float visible = enemyNode && !Path_NodesVisible(node, enemyNode) ? 0.0f : 1.0f;
    score = ai_coverScore_visibility->current.value * visible + score;
    const float coverType = ((1u << (static_cast<unsigned int>(node->constant.type) & 31u)) & 0x3800u) ? 0.0f : 1.0f;
    score = ai_coverScore_coverType->current.value * coverType + score;
    score += ai_coverScore_nodeAngle->current.value * nodeAngle;
    score = Actor_Human_CoverTargetDirection_SP(self, node) * ai_coverScore_targetDir->current.value + score;
    const float playerLos = node->dynamic.inPlayerLOSTime >= level.time && self->sentient->eTeam == 2 ? 0.0f : 1.0f;
    score = ai_coverScore_playerLos->current.value * playerLos + score;
    const float priority = (node->constant.spawnflags & 0x40) ? 1.0f : 0.0f;
    score = ai_coverScore_priority->current.value * priority + score;
    if ( nodeAngle > 0.0f && ai_coverScore_flanking->current.value > 0.0f )
        score = Actor_Human_CoverFlanking_SP(self, node) * ai_coverScore_flanking->current.value + score;
    return score;
}

float Actor_Human_GrenadeCoverScore_SP(actor_s *self, const pathnode_t *node)
{
    const float dx = self->ent->r.currentOrigin[0] - node->constant.vOrigin[0];
    const float dy = self->ent->r.currentOrigin[1] - node->constant.vOrigin[1];
    const float dz = self->ent->r.currentOrigin[2] - node->constant.vOrigin[2];
    const float lengthSq = (dx * dx + dy * dy) + dz * dz;
    const float upper = lengthSq - 1440000.0f >= 0.0f ? 1440000.0f : lengthSq;
    const float clamped = -lengthSq >= 0.0f ? 0.0f : upper;
    const float distance = (1.0f - clamped * 6.944444521650439e-7f)
        * ai_coverScore_distance->current.value;
    float visible = 1.0f;
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( enemy )
    {
        const pathnode_t *enemyNode = Sentient_NearestNode(enemy);
        if ( enemyNode && !Path_NodesVisible(node, enemyNode) )
            visible = 0.0f;
    }
    const float cover = ((1u << node->constant.type) & 0x3800u) ? 0.0f : 1.0f;
    float score = ai_coverScore_coverType->current.value * cover
        + (ai_coverScore_visibility->current.value * visible + distance);
    score = Actor_Human_CoverNodeAngle_SP(self, node) * ai_coverScore_nodeAngle->current.value + score;
    const float priority = node->constant.spawnflags & 0x40u ? 1.0f : 0.0f;
    return ai_coverScore_priority->current.value * priority + score;
}

bool Actor_Human_CoverUsable_SP(actor_s *self, pathnode_t *node)
{
    if ( !Path_CanClaimNode(node, self->sentient) )
        return false;
    scr_animscript_t *script;
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( enemy )
    {
        Sentient_NearestNode(enemy);
        const gentity_s *target = Actor_GetTargetEntity(self);
        if ( target )
        {
            const float dx = target->r.currentOrigin[0] - node->constant.vOrigin[0];
            const float dy = target->r.currentOrigin[1] - node->constant.vOrigin[1];
            if ( 0.0f > node->constant.forward[1] * dy + node->constant.forward[0] * dx )
                return false;
        }
        if ( Actor_Human_NodeAnimUsable_SP(self, node, true, &script) && !script )
            return false;
    }
    else if ( Actor_Human_NodeAnim_SP(self, node, &script) && !script )
        return false;
    return true;
}

static int Actor_Human_FilterCover_SP(actor_s *self, pathsort_t *nodes, int count, gentity_s *volume)
{
    for ( int i = 0; i < count; )
    {
        pathnode_t *node = nodes[i].node;
        if ( !Actor_Human_CoverUsable_SP(self, node)
            || (volume && !SV_EntityContact(node->constant.vOrigin, node->constant.vOrigin, volume)) )
        {
            nodes[i] = nodes[--count];
            continue;
        }
        nodes[i].distMetric = Actor_Human_CoverDistance_SP(self, node);
        nodes[i].metric = Actor_Human_CoverScore_SP(self, node);
        ++i;
    }
    return count;
}

static int __cdecl Actor_Human_CoverCompare_SP(const void *left, const void *right)
{
    const float difference = static_cast<const pathsort_t *>(left)->metric - static_cast<const pathsort_t *>(right)->metric;
    if ( 0.0f > difference )
        return -1;
    if ( difference > 0.0f )
        return 1;
    return 0;
}

static int Actor_Human_FindCover_SP(actor_s *self, pathnode_t **output, int requested)
{
    pathsort_t nodes[256];
    int count = Path_NodesInCylinder(self->codeGoal.pos, self->codeGoal.radius, self->codeGoal.height, nodes, 256, 0x83ffcu);
    count = Actor_Human_FilterCover_SP(self, nodes, count, self->codeGoal.volume);
    self->numCoverNodesInGoal = count;
    for ( int i = 0; i < count; ++i )
        nodes[i].metric -= nodes[i].distMetric;
    qsort(nodes, count, sizeof(pathsort_t), Actor_Human_CoverCompare_SP);
    for ( int i = 0; i < count; ++i )
        if ( nodes[i].node != self->sentient->pClaimedNode || i == count - 1 )
            nodes[i].metric = nodes[i].distMetric + nodes[i].metric;
    qsort(nodes, count, sizeof(pathsort_t), Actor_Human_CoverCompare_SP);
    const int first = count > requested ? count - requested : 0;
    int result = 0;
    for ( int i = first; i < count; ++i )
        output[result++] = nodes[i].node;
    return result;
}

static bool Actor_Human_NodeInsideGoal_SP(const pathnode_t *node, const actor_goal_s *goal)
{
    const float dz = node->constant.vOrigin[2] - goal->pos[2];
    if ( dz * dz > goal->height * goal->height )
        return false;
    const float dy = goal->pos[1] - node->constant.vOrigin[1];
    const float dx = goal->pos[0] - node->constant.vOrigin[0];
    if ( dy * dy + dx * dx > goal->radius * goal->radius )
        return false;
    return !goal->volume || SV_EntityContact(node->constant.vOrigin, node->constant.vOrigin, goal->volume) != 0;
}

static pathnode_t *Actor_Human_SelectCover_SP(actor_s *self)
{
    pathnode_t *claimed = self->sentient->pClaimedNode;
    bool claimedInGoal = false;
    if ( claimed && Actor_Human_NodeInsideGoal_SP(claimed, &self->codeGoal) )
    {
        claimedInGoal = true;
        if ( Actor_Human_CoverUsable_SP(self, claimed) )
            return claimed;
    }
    if ( !self->sentient->targetEnt.isDefined() && self->codeGoal.node )
    {
        pathnode_t *node = self->codeGoal.node;
        return Actor_Human_CoverUsable_SP(self, node)
            && Actor_PointAtGoal(node->constant.vOrigin, &self->codeGoal) ? node : NULL;
    }
    pathnode_t *best;
    if ( Actor_Human_FindCover_SP(self, &best, 1) )
        return best;
    return claimedInGoal ? claimed : NULL;
}

static void Actor_TryPathToArrivalPos_SP(actor_s *self)
{
    static path_t pathBackup; // retail 0x01A505F0

    memcpy(&pathBackup, &self->Path, sizeof(path_t));
    if ( !Actor_FindPath(self, self->arrivalInfo.animscriptOverrideRunToPos, 1, false) )
    {
        Actor_ClearPath(self);
        memcpy(&self->Path, &pathBackup, sizeof(path_t));
        if ( self->Path.wPathLen > 0 && self->Path.wNegotiationStartNode > 0 )
            ++Path_ConvertIndexToNode(self->Path.pts[self->Path.wNegotiationStartNode].iNodeNum)->dynamic.userCount;
        self->arrivalInfo.animscriptOverrideRunTo = 0;
        self->arrivalInfo.arrivalNotifyRequested = 0;
    }
}

// Retail 0x00488D70: per-think goal and path maintenance for the exposed
// state (repath throttle on iTeamMoveWaitTime, bad-place goals, goal_changed
// notify, enemy-goal switching and the stop-for-enemy decision).
static void Actor_FindPathToGoal_SP(actor_s *self)
{
    pathnode_t *node = NULL; // species-0 candidate selection not reconstructed

    if ( self->ent->tagInfo )
    {
        Actor_ClearPath(self);
        return;
    }
    const int hadPath = Actor_HasPath(self);
    if ( !hadPath && level.time < self->iTeamMoveWaitTime )
        return;

    if ( self->badPlaceAwareness > 0.0f && Actor_IsGoalInAnyBadPlace_SP(self->codeGoal.pos) )
        goto clear_path;

    if ( self->fixedNode )
    {
        // Retail tail-calls the fixed-node controller 0x00667C80 (not
        // reconstructed; zombies never use fixed nodes).  Keep the previous
        // bounded behaviour for that case.
        self->useEnemyGoal = false;
        Actor_UpdateGoalPos(self);
        Actor_FindPathToGoalDirect(self);
        return;
    }

    {
        const bool enemyKnown = Actor_EnemyPosRecentlyKnown_SP(self, hadPath);
        if ( !enemyKnown )
            self->useEnemyGoal = false;

        const float prevGoal[3] = { self->codeGoal.pos[0], self->codeGoal.pos[1], self->codeGoal.pos[2] };
        Actor_UpdateGoalPos(self);
        self->goalPosChanged = self->codeGoal.pos[0] != prevGoal[0]
                            || self->codeGoal.pos[1] != prevGoal[1]
                            || self->codeGoal.pos[2] != prevGoal[2];
        if ( self->goalPosChanged )
            Scr_Notify(self->ent, scr_const.goal_changed, 0);

        if ( Actor_KeepClaimedNode(self) )
            goto clear_path;

        sentient_s *sentient = self->sentient;
        pathnode_t *prevClaimed = sentient->pClaimedNode;

        if ( self->arrivalInfo.animscriptOverrideRunTo )
        {
            Actor_TryPathToArrivalPos_SP(self);
        }
        else if ( !self->useEnemyGoal )
        {
            Actor_FindPathToGoalDirect(self);
        }
        else
        {
            // Retail 0x00489022: with no candidate node the enemy goal is
            // dropped again and any path to it discarded.
            self->useEnemyGoal = false;
            Actor_UpdateGoalPos(self);
            if ( Actor_HasPath(self) )
            {
                Actor_ClearPath(self);
                Actor_TeamMoveBlocked(self);
            }
        }

        if ( Actor_CheckStopForEnemy_SP(self, enemyKnown, node, hadPath) )
        {
            // Retail 0x00488E20 (unconditional clear + block here).
            Actor_ClearPath(self);
            Actor_TeamMoveBlocked(self);
            return;
        }

        if ( node || Actor_HasPath(self) )
            Sentient_ClaimNode(sentient, node);
        if ( self->goalPosChanged )
            return;
        if ( sentient->pClaimedNode && prevClaimed != sentient->pClaimedNode )
        {
            self->goalPosChanged = true;
            Scr_Notify(self->ent, scr_const.goal_changed, 0);
        }
        return;
    }

clear_path:
    if ( Actor_HasPath(self) )
    {
        Actor_ClearPath(self);
        Actor_TeamMoveBlocked(self);
    }
}

static bool Actor_Human_NearFixedGoal_SP(const float *point, const float *goal)
{
    const float dz = goal[2] - point[2];
    if ( dz * dz > 6400.0f )
        return false;
    const float dy = point[1] - goal[1];
    const float dx = point[0] - goal[0];
    return dy * dy + dx * dx <= 900.0f;
}

static bool Actor_Human_HoldingFixedGoal_SP(actor_s *self)
{
    gentity_s *target = self->sentient->targetEnt.isDefined()
        ? self->sentient->targetEnt.ent() : NULL;
    if ( !target )
        return false;
    if ( target->sentient
        && level.time - self->sentientInfo[target->sentient - level.sentients].lastKnownPosTime > 10000 )
        return false;

    const float remaining = 64.0f - self->codeGoal.radius;
    const float radius = remaining >= 0.0f ? self->codeGoal.radius : 64.0f;
    if ( self->pAnimScriptFunc != &Actor_SP_GetAnimScriptStorage(AI_SPECIES_HUMAN)->combat )
        return false;
    const float dz = self->ent->r.currentOrigin[2] - self->codeGoal.pos[2];
    if ( dz * dz > 6400.0f )
        return false;
    const float dy = self->codeGoal.pos[1] - self->ent->r.currentOrigin[1];
    const float dx = self->codeGoal.pos[0] - self->ent->r.currentOrigin[0];
    return dy * dy + dx * dx <= radius * radius;
}

static bool Actor_Human_FixedGoalSafe_SP(actor_s *self)
{
    if ( Actor_HasPath(self) )
    {
        if ( Actor_Human_NearFixedGoal_SP(self->Path.vFinalGoal, self->codeGoal.pos)
            || (self->arrivalInfo.animscriptOverrideRunTo
                && Actor_Human_NearFixedGoal_SP(self->Path.vFinalGoal,
                    self->arrivalInfo.animscriptOverrideRunToPos)) )
            return true;
    }
    else if ( Actor_Human_NearFixedGoal_SP(self->ent->r.currentOrigin, self->codeGoal.pos) )
    {
        self->commitToFixedNode = false;
        return true;
    }

    pathnode_t *node = self->codeGoal.node;
    if ( node && !Path_CanClaimNode(node, self->sentient) )
    {
        if ( node->dynamic.pOwner.isDefined() )
        {
            Scr_AddEntity(node->dynamic.pOwner.sentient()->ent, SCRIPTINSTANCE_SERVER);
            Scr_Notify(self->ent, scr_const.node_taken, 1);
        }
        return false;
    }
    gentity_s *enemy = Actor_IsKnownEnemyInRegion(self,
        self->fixedNodeSafeVolume.isDefined() ? self->fixedNodeSafeVolume.ent() : NULL,
        self->codeGoal.pos, self->fixedNodeSafeRadius);
    if ( !enemy )
        return true;
    Scr_AddEntity(enemy, SCRIPTINSTANCE_SERVER);
    Scr_Notify(self->ent, scr_const.node_not_safe, 1);
    return false;
}

// Retail 0x0046C830, used for fixed goals, cover selection and UseCoverNode.
static bool Actor_Human_FindPathToNode_SP(actor_s *self, pathnode_t *node)
{
    const bool hadPath = Actor_HasPath(self);
    if ( !hadPath && level.time < self->pathWaitTime )
    {
        Actor_ClearPileUp(self);
        return false;
    }
    // Retail paths to the node's position, which starts from the actor's
    // nearest node even when none is visible (as after a scripted vault that
    // leaves the actor inside monster clip); Actor_FindPathToNode needs a
    // visible start node.
    const bool validPath = Actor_FindPath(self, node->constant.vOrigin, 1, false);
    if ( !Actor_HasPath(self) )
    {
        Actor_ClearPileUp(self);
        if ( !validPath )
            Actor_HandleInvalidPath(self);
        return validPath;
    }
    if ( !hadPath && ((1u << (static_cast<unsigned int>(node->constant.type) & 31)) & 0x3C0u) == 0 )
    {
        const float dz = self->ent->r.currentOrigin[2] - node->constant.vOrigin[2];
        const float dy = node->constant.vOrigin[1] - self->ent->r.currentOrigin[1];
        const float dx = node->constant.vOrigin[0] - self->ent->r.currentOrigin[0];
        if ( !(dz * dz > 6400.0f) && dy * dy + dx * dx <= 225.0f
            && Actor_PointAtGoal(self->ent->r.currentOrigin, &self->codeGoal) )
        {
            Actor_ClearPath(self);
            Actor_ClearPileUp(self);
        }
    }
    return true;
}

static void Actor_Human_FindPathToFixedGoal_SP(actor_s *self)
{
    self->useEnemyGoal = false;
    const float previous[3] = { self->codeGoal.pos[0], self->codeGoal.pos[1], self->codeGoal.pos[2] };
    Actor_UpdateGoalPos(self);
    self->goalPosChanged = self->codeGoal.pos[0] != previous[0]
        || self->codeGoal.pos[1] != previous[1] || self->codeGoal.pos[2] != previous[2];
    if ( self->goalPosChanged )
    {
        Scr_Notify(self->ent, scr_const.goal_changed, 0);
        self->commitToFixedNode = false;
    }
    if ( Actor_Human_HoldingFixedGoal_SP(self) )
        return;
    if ( self->keepClaimedNode )
    {
        if ( Actor_HasPath(self) )
        {
            Actor_ClearPath(self);
            Actor_TeamMoveBlocked(self);
        }
        return;
    }
    if ( self->keepClaimedNodeInGoal )
    {
        pathnode_t *claimed = self->sentient->pClaimedNode;
        if ( claimed && Actor_PointAtGoal(claimed->constant.vOrigin, &self->codeGoal) )
        {
            if ( Actor_HasPath(self) )
            {
                Actor_ClearPath(self);
                Actor_TeamMoveBlocked(self);
            }
            return;
        }
        self->keepClaimedNodeInGoal = false;
    }
    if ( Actor_UsingCoverAnim_SP(self) )
        self->Path.flags |= 0x100;

    pathnode_t *node = self->codeGoal.node;
    pathnode_t *previousClaimed = self->sentient->pClaimedNode;
    if ( !Actor_Human_FixedGoalSafe_SP(self) && !self->commitToFixedNode )
    {
        Actor_ClearPath(self);
        Actor_TeamMoveBlocked(self);
        return;
    }
    if ( self->arrivalInfo.animscriptOverrideRunTo )
    {
        Actor_TryPathToArrivalPos_SP(self);
    }
    else if ( node )
    {
        if ( !Actor_Human_FindPathToNode_SP(self, node) )
        {
            Actor_TeamMoveBlocked(self);
            node = NULL;
        }
        else if ( !self->commitToFixedNode && Actor_HasPath(self) )
        {
            self->commitToFixedNode = true;
            Scr_Notify(self->ent, scr_const.start_move, 0);
        }
    }
    else
    {
        Actor_FindPathToGoalDirect(self);
        if ( Actor_HasPath(self) && !self->commitToFixedNode )
        {
            self->commitToFixedNode = true;
            Scr_Notify(self->ent, scr_const.start_move, 0);
        }
    }
    if ( node ? Path_CanClaimNode(node, self->sentient) : Actor_HasPath(self) )
        Sentient_ClaimNode(self->sentient, node);
    if ( !self->goalPosChanged && self->sentient->pClaimedNode
        && previousClaimed != self->sentient->pClaimedNode )
    {
        self->goalPosChanged = true;
        Scr_Notify(self->ent, scr_const.goal_changed, 0);
        self->commitToFixedNode = false;
    }
}

static bool Actor_Human_ArrivalGoalNear_SP(const float *point, const float *goal)
{
    const double dx = static_cast<double>(goal[0]) - point[0];
    const double dy = static_cast<double>(goal[1]) - point[1];
    const double dz = static_cast<double>(goal[2]) - point[2];
    return (dx * dx + dz * dz) + dy * dy < 1.0;
}

pathnode_t *Actor_Human_FindBestCoverNode_SP(actor_s *self)
{
    pathnode_t *node;
    return Actor_Human_FindCover_SP(self, &node, 1) ? node : nullptr;
}

bool Actor_Human_UseCoverNode_SP(actor_s *self, pathnode_t *node)
{
    const ai_state_t state = self->eState[self->stateLevel];
    if ((state != AIS_EXPOSED && state != AIS_TURRET)
        || !Actor_Human_CoverUsable_SP(self, node))
        return false;
    if (!self->ent->tagInfo && !Actor_Human_FindPathToNode_SP(self, node))
    {
        Actor_TeamMoveBlocked(self);
        return false;
    }
    Sentient_ClaimNode(self->sentient, node);
    self->iPotentialCoverNodeCount = 0;
    if (self->eState[self->stateLevel] != AIS_EXPOSED)
        Actor_SetState(self, AIS_EXPOSED);
    Actor_SetSubState(self, STATE_EXPOSED_COMBAT);
    return true;
}

int Actor_CheckCoverExitPosWithPath_SP(actor_s *self, const float *exitPos)
{
    if (!Actor_HasPath(self))
        return 0;
    const float *origin = self->ent->r.currentOrigin;
    const float dx = exitPos[0] - origin[0];
    const float dy = exitPos[1] - origin[1];
    const float exitDistanceSq = dy * dy + dx * dx;
    float distanceLimitSq = 16384.0f;
    if (!(16384.0f - exitDistanceSq >= 0.0f))
        distanceLimitSq = exitDistanceSq;
    const int first = self->Path.wPathLen - 2;
    int last = self->Path.wPathLen - 3;
    if (last < self->Path.wNegotiationStartNode)
        last = self->Path.wNegotiationStartNode;
    int behindCount = 0;
    for (int i = first; i >= last; --i)
    {
        const float px = self->Path.pts[i].vOrigPoint[0] - origin[0];
        const float py = self->Path.pts[i].vOrigPoint[1] - origin[1];
        if (px * dx + py * dy < 0.0f && ++behindCount > 1)
            return 0;
        if (py * py + px * px > distanceLimitSq)
            return i != first || behindCount == 0;
    }
    return 1;
}

void Actor_Human_FindPathToGoal_SP(actor_s *self)
{
    const int previousArrivalOverride = self->arrivalInfo.animscriptOverrideRunTo;
    pathnode_t *node = NULL;
    if ( self->ent->tagInfo )
    {
        Actor_ClearPath(self);
        return;
    }
    const bool hadPath = Actor_HasPath(self);
    if ( !hadPath && level.time < self->iTeamMoveWaitTime )
        return;
    if ( self->badPlaceAwareness > 0.0f && Actor_IsGoalInAnyBadPlace_SP(self->codeGoal.pos) )
    {
        if ( Actor_HasPath(self) )
        {
            Actor_ClearPath(self);
            Actor_TeamMoveBlocked(self);
        }
        return;
    }
    if ( self->fixedNode )
    {
        Actor_Human_FindPathToFixedGoal_SP(self);
        return;
    }
    const bool enemyKnown = Actor_EnemyPosRecentlyKnown_SP(self, hadPath);
    if ( !enemyKnown )
        self->useEnemyGoal = false;
    const float previous[3] = { self->codeGoal.pos[0], self->codeGoal.pos[1], self->codeGoal.pos[2] };
    Actor_UpdateGoalPos(self);
    self->goalPosChanged = self->codeGoal.pos[0] != previous[0]
        || self->codeGoal.pos[1] != previous[1] || self->codeGoal.pos[2] != previous[2];
    if ( self->goalPosChanged )
        Scr_Notify(self->ent, scr_const.goal_changed, 0);
    if ( Actor_KeepClaimedNode(self) )
    {
        if ( Actor_HasPath(self) )
        {
            Actor_ClearPath(self);
            Actor_TeamMoveBlocked(self);
        }
        return;
    }
    if ( self->species == AI_SPECIES_HUMAN )
    {
        if ( self->eState[self->stateLevel] == AIS_EXPOSED
            && self->eSubState[self->stateLevel] == STATE_EXPOSED_COMBAT
            && level.time < self->exposedStartTime + self->exposedDuration
            && !self->arrivalInfo.animscriptOverrideRunTo )
            return;
        if ( Actor_UsingCoverAnim_SP(self) )
            self->Path.flags |= 0x100;
        node = Actor_Human_SelectCover_SP(self);
    }
    pathnode_t *previousClaimed = self->sentient->pClaimedNode;
    if ( node && previousArrivalOverride && !self->arrivalInfo.animscriptOverrideRunTo
        && node == previousClaimed && Actor_HasPath(self)
        && Actor_Human_ArrivalGoalNear_SP(self->Path.vFinalGoal, self->arrivalInfo.animscriptOverrideRunToPos) )
        self->arrivalInfo.animscriptOverrideRunTo = 1;
    if ( self->arrivalInfo.animscriptOverrideRunTo )
    {
        Actor_TryPathToArrivalPos_SP(self);
    }
    else if ( node )
    {
        if ( !Actor_Human_FindPathToNode_SP(self, node) )
        {
            if ( !Actor_HasActiveSuppression_SP(self) )
                Path_MarkNodeInvalid(node, self->sentient->eTeam);
            Actor_TeamMoveBlocked(self);
            node = NULL;
        }
        else if ( !Actor_HasPath(self) && self->useEnemyGoal )
        {
            if ( !Actor_PointAtGoal(self->ent->r.currentOrigin, &self->codeGoal)
                || !Actor_PointNearNode(self->ent->r.currentOrigin, node) )
            {
                self->useEnemyGoal = false;
                Actor_UpdateGoalPos(self);
            }
            Actor_TeamMoveBlocked(self);
        }
    }
    else if ( !self->useEnemyGoal )
    {
        Actor_FindPathToGoalDirect(self);
    }
    else
    {
        self->useEnemyGoal = false;
        Actor_UpdateGoalPos(self);
        if ( Actor_HasPath(self) )
        {
            Actor_ClearPath(self);
            Actor_TeamMoveBlocked(self);
        }
    }
    if ( Actor_CheckStopForEnemy_SP(self, enemyKnown, node, hadPath) )
    {
        Actor_ClearPath(self);
        Actor_TeamMoveBlocked(self);
        return;
    }
    if ( node || Actor_HasPath(self) )
        Sentient_ClaimNode(self->sentient, node);
    if ( !self->goalPosChanged && self->sentient->pClaimedNode
        && previousClaimed != self->sentient->pClaimedNode )
    {
        self->goalPosChanged = true;
        Scr_Notify(self->ent, scr_const.goal_changed, 0);
    }
}

// Retail 0x007D30D0: in combat with the enemy visible, should the remaining
// path be abandoned?
static bool Actor_Exposed_ShouldClearCombatPath_SP(actor_s *self)
{
    if ( self->pPileUpActor || self->pCloseEnt.isDefined() )
        return true;
    if ( !Actor_PointAtGoal(self->Path.vFinalGoal, &self->codeGoal) )
        return false;
    if ( self->sentient->pClaimedNode && !Actor_KeepClaimedNode(self) )
        return Actor_PointAt(self->ent->r.currentOrigin, self->sentient->pClaimedNode->constant.vOrigin);

    float shrink = self->codeGoal.radius * 0.5f;
    if ( shrink >= 64.0f )
        shrink = 64.0f;
    // Retail 0x004AC4E0: inside the goal cylinder shrunk by 'shrink'.
    const float *pos = self->ent->r.currentOrigin;
    const float dz = pos[2] - self->codeGoal.pos[2];
    if ( dz * dz > self->codeGoal.height * self->codeGoal.height )
        return false;
    const float dx = self->codeGoal.pos[0] - pos[0];
    const float dy = self->codeGoal.pos[1] - pos[1];
    const float r = self->codeGoal.radius - shrink;
    return dx * dx + dy * dy <= r * r;
}

// Retail 0x007C0E30: standing at the goal but well off its centre; switch to
// a code-driven stop so the actor can be nudged without a script change.
static void Actor_Exposed_CheckCodeStop_SP(actor_s *self)
{
    if ( self->useEnemyGoal
        || self->eAnimMode == AI_ANIM_MOVE_CODE
        || self->eAnimMode == AI_ANIM_USE_ANGLE_DELTAS
        || self->mayMoveTime + 1000 > level.time
        || Actor_KeepClaimedNode(self) )
    {
        return;
    }
    const float r = self->codeGoal.radius - 30.0f;
    if ( r > 0.0f )
    {
        const float dx = self->codeGoal.pos[0] - self->ent->r.currentOrigin[0];
        const float dy = self->codeGoal.pos[1] - self->ent->r.currentOrigin[1];
        if ( dx * dx + dy * dy < r * r )
            return;
    }
    self->moveMode = AI_MOVE_STOP;
    self->eAnimMode = AI_ANIM_MOVE_CODE;
}

// Retail 0x007D2D80: exposed substate transitions, run before dispatch.
static void Actor_Exposed_DecideSubState_SP(actor_s *self)
{
    if ( !Actor_GetTargetEntity(self) )
    {
        Actor_SetSubState(self, STATE_EXPOSED_NONCOMBAT);
        return;
    }
    const ai_substate_t subState = self->eSubState[self->stateLevel];
    if ( subState == STATE_EXPOSED_NONCOMBAT )
    {
        if ( Actor_EnemyRecentlyVisible_SP(self, 1) )
            Actor_SetSubState(self, STATE_EXPOSED_COMBAT);
    }
    else if ( subState == STATE_EXPOSED_REACQUIRE_MOVE )
    {
        if ( !Actor_HasPath(self) || self->pPileUpActor || self->pCloseEnt.isDefined() )
            Actor_SetSubState(self, STATE_EXPOSED_COMBAT);
        // Retail additionally requires a clear muzzle-to-enemy capsule trace
        // (0x0059BAA0, not reconstructed) before leaving the reacquire move
        // early; without it the move simply runs to the end of its path.
    }
}

// Retail 0x007D2E70: noncombat substate controller.

bool Actor_Human_NodeAnim_SP(actor_s *self, const pathnode_t *node, scr_animscript_t **anim)
{
    AnimScriptList *scripts = g_animScriptTable[AI_SPECIES_HUMAN];
    switch ( node->constant.type )
    {
    case NODE_COVER_STAND: *anim = &scripts->cover_stand; break;
    case NODE_COVER_CROUCH:
    case NODE_COVER_CROUCH_WINDOW:
    case NODE_TURRET: *anim = &scripts->cover_crouch; break;
    case NODE_COVER_PRONE: *anim = &scripts->cover_prone; break;
    case NODE_COVER_RIGHT: *anim = &scripts->cover_right; break;
    case NODE_COVER_LEFT: *anim = &scripts->cover_left; break;
    case NODE_COVER_WIDE_RIGHT: *anim = &scripts->cover_wide_right; break;
    case NODE_COVER_WIDE_LEFT: *anim = &scripts->cover_wide_left; break;
    case NODE_COVER_PILLAR: *anim = &g_actorSpCoverPillar; break;
    case NODE_CONCEALMENT_STAND: *anim = &scripts->concealment_stand; break;
    case NODE_CONCEALMENT_CROUCH: *anim = &scripts->concealment_crouch; break;
    case NODE_CONCEALMENT_PRONE: *anim = &scripts->concealment_prone; break;
    case NODE_GUARD:
        *anim = (node->constant.spawnflags & 0x80) != 0
            && (!Actor_GetTargetEntity(self) || self->grenadeAwareness == 0.0f)
            ? &scripts->stop : &scripts->combat;
        break;
    default:
        *anim = NULL;
        return (node->constant.spawnflags & 0x8000) != 0;
    }
    return true;
}

void Actor_Human_NodeAngles_SP(const pathnode_t *node, float *angles)
{
    const float ordinary[7] = { 81225.0f, -45.0f, 45.0f, -25.0f, 25.0f, -35.0f, 35.0f };
    const float window[7] = { 81225.0f, -30.0f, 10.0f, -15.0f, 1.0f, -20.0f, 5.0f };
    const float prone[7] = { 640000.0f, -30.0f, 30.0f, -15.0f, 15.0f, -20.0f, 20.0f };
    const float right[7] = { 81225.0f, -60.0f, 14.0f, -10.0f, -1.0f, -35.0f, 5.0f };
    const float left[7] = { 81225.0f, -12.0f, 60.0f, 1.0f, 10.0f, -5.0f, 35.0f };
    const float concealed[7] = { 81225.0f, -30.0f, 30.0f, -15.0f, 15.0f, -20.0f, 20.0f };
    const float fallback[7] = { 0.0f, -55.0f, 55.0f, -25.0f, 25.0f, -35.0f, 35.0f };
    const float *values = fallback;
    switch ( node->constant.type )
    {
    case NODE_COVER_STAND:
    case NODE_COVER_CROUCH:
    case NODE_COVER_PILLAR:
    case NODE_CONCEALMENT_STAND:
    case NODE_CONCEALMENT_CROUCH: values = ordinary; break;
    case NODE_COVER_CROUCH_WINDOW: values = window; break;
    case NODE_COVER_PRONE: values = prone; break;
    case NODE_COVER_RIGHT:
    case NODE_COVER_WIDE_RIGHT: values = right; break;
    case NODE_COVER_LEFT:
    case NODE_COVER_WIDE_LEFT: values = left; break;
    case NODE_CONCEALMENT_PRONE: values = concealed; break;
    case NODE_TURRET:
        angles[0] = 81225.0f;
        if ( node->dynamic.turretEntNumber < 0 )
        {
            angles[1] = -45.0f;
            angles[2] = 45.0f;
        }
        else
        {
            const TurretInfo *turret = g_entities[node->dynamic.turretEntNumber].pTurretInfo;
            angles[1] = AngleNormalize180(turret->arcmin[1]);
            angles[2] = AngleNormalize180(turret->arcmax[1]);
        }
        angles[3] = angles[5] = angles[1];
        angles[4] = angles[6] = angles[2];
        return;
    default: break;
    }
    memcpy(angles, values, sizeof(ordinary));
}

bool Actor_Human_NodeFacingPoint_SP(const float *point, const pathnode_t *node, const float *angles)
{
    const float dy = point[1] - node->constant.vOrigin[1];
    const float dx = point[0] - node->constant.vOrigin[0];
    const float yaw = static_cast<float>(std::atan2(static_cast<double>(dy), static_cast<double>(dx)))
        * 57.2957763671875f;
    const float relative = AngleNormalize180(yaw - node->constant.fAngle);
    return relative >= angles[1] && angles[2] >= relative;
}

static bool Actor_Human_NodeEngagesPoint_SP(const float *point, const pathnode_t *node, const float *angles)
{
    const float dy = node->constant.vOrigin[1] - point[1];
    const float dx = node->constant.vOrigin[0] - point[0];
    if ( angles[0] > dy * dy + dx * dx )
        return false;
    return Actor_Human_NodeFacingPoint_SP(point, node, angles);
}

static bool Actor_Human_NodeAnimThreat_SP(actor_s *self, const pathnode_t *node, bool regardlessVisible)
{
    float angles[7];
    Actor_Human_NodeAngles_SP(node, angles);
    gentity_s *target = Actor_GetTargetEntity(self);
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( enemy )
    {
        if ( (enemy->ent->flags & 4) != 0 || Actor_CheckIgnore(self->sentient, enemy) )
            return true;
        const sentient_info_t *info = &self->sentientInfo[enemy - level.sentients];
        if ( info->lastKnownPosTime <= 0 || (!regardlessVisible && !Actor_CanSeeEnemy(self)) )
            return true;
        return Actor_Human_NodeEngagesPoint_SP(enemy->ent->r.currentOrigin, node, angles)
            || Actor_Human_NodeEngagesPoint_SP(info->vLastKnownPos, node, angles);
    }
    if ( !target )
    {
        if ( !regardlessVisible || !self->pGrenade.isDefined() )
            return true;
        target = self->pGrenade.ent();
    }
    else if ( !regardlessVisible && !Actor_CanSeeEntity(self, target) )
    {
        return true;
    }
    return Actor_Human_NodeEngagesPoint_SP(target->r.currentOrigin, node, angles);
}

bool Actor_Human_NodeAnimUsable_SP(
    actor_s *self, const pathnode_t *node, bool regardlessVisible, scr_animscript_t **anim)
{
    if ( !Actor_Human_NodeAnim_SP(self, node, anim) )
        return false;
    if ( Actor_Human_NodeAnimThreat_SP(self, node, regardlessVisible) )
        return *anim != NULL;
    *anim = NULL;
    return true;
}

bool Actor_Human_AtClaimedNode_SP(actor_s *self)
{
    if ( Actor_KeepClaimedNode(self) )
        return true;
    const pathnode_t *node = self->sentient->pClaimedNode;
    const float dz = self->ent->r.currentOrigin[2] - node->constant.vOrigin[2];
    if ( dz * dz > 6400.0f )
        return false;
    const float dy = node->constant.vOrigin[1] - self->ent->r.currentOrigin[1];
    const float dx = node->constant.vOrigin[0] - self->ent->r.currentOrigin[0];
    return 225.0f >= dy * dy + dx * dx;
}

void Actor_Human_ExposedCombatAnim_SP(actor_s *self)
{
    Actor_CheckCollisions(self);
    Actor_ClearPileUp(self);
    self->bUseGoalWeight = false;
    const pathnode_t *node = self->sentient->pClaimedNode;
    if ( self->fixedNode )
    {
        if ( node != self->codeGoal.node )
            node = NULL;
        if ( level.time <= self->exposedStartTime + 2000 )
            goto combat;
    }
    if ( node && Actor_Human_AtClaimedNode_SP(self) )
    {
        scr_animscript_t *anim;
        if ( Actor_Human_NodeAnimUsable_SP(self, node, false, &anim) )
        {
            if ( anim )
            {
                Actor_SetAnimScript(self, anim, AI_MOVE_STOP, AI_ANIM_MOVE_CODE, AI_ANIM_FUNCTION_STOP);
                return;
            }
            if ( !self->fixedNode )
                Actor_NodeClaimRevoked(self, 5000);
        }
    }
    if ( self->fixedNode && self->pAnimScriptFunc != &g_animScriptTable[self->species]->combat )
        self->exposedStartTime = level.time;
combat:
    Actor_SetAnimScript(self, &g_animScriptTable[self->species]->combat, AI_MOVE_STOP,
        self->pCloseEnt.isDefined() ? AI_ANIM_MOVE_CODE : AI_ANIM_USE_BOTH_DELTAS,
        AI_ANIM_FUNCTION_COMBAT);
}

static void Actor_Human_ExposedCombat_SP(actor_s *self)
{
    Actor_Human_ExposedCombatAnim_SP(self);
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( Actor_IsAtGoal(self) && enemy )
    {
        Actor_Exposed_CheckCodeStop_SP(self);
        const int seen = self->sentientInfo[enemy - level.sentients].VisCache.iLastVisTime;
        const pathnode_t *node = self->sentient->pClaimedNode;
        if ( (!seen || level.time - seen >= 10000) && node && (node->constant.spawnflags & 0x8000) != 0 )
        {
            scr_animscript_t *anim;
            if ( !Actor_Human_NodeAnimUsable_SP(self, node, true, &anim) || anim )
            {
                Actor_SetOrientMode(self, AI_ORIENT_TO_GOAL);
                return;
            }
        }
    }
    Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY);
}

static bool Actor_Human_ClearShot_SP(actor_s *self)
{
    float target[3], muzzle[3];
    Actor_GetTargetLookPosition(self, target);
    if ( !Actor_GetMuzzleInfo(self, muzzle, NULL) )
        return false;
    const float dx = target[0] - muzzle[0];
    const float dz = target[2] - muzzle[2];
    const float dy = target[1] - muzzle[1];
    if ( dx * dx + dz * dz + dy * dy > level.fFogOpaqueDistSqrd )
        return false;
    trace_t trace = {};
    col_context_t context;
    G_TraceCapsule(&trace, muzzle, vec3_origin, vec3_origin, target,
        self->ent->s.number, 0x200C861, &context);
    if ( trace.fraction == 1.0f )
        return true;
    const unsigned int hit = Trace_GetEntityHitId(&trace);
    if ( self->sentient->targetEnt.isDefined() && self->sentient->targetEnt.entnum() == hit )
        return true;
    const sentient_s *hitSentient = g_entities[hit].sentient;
    return hitSentient && hitSentient->eTeam != self->sentient->eTeam;
}

static void Actor_Human_ExposedDecideSubState_SP(actor_s *self)
{
    if ( self->flashBanged )
    {
        Actor_SetSubState(self, STATE_EXPOSED_FLASHBANGED);
        return;
    }
    if ( !Actor_GetTargetEntity(self) )
    {
        Actor_SetSubState(self, STATE_EXPOSED_NONCOMBAT);
        return;
    }
    const ai_substate_t substate = self->eSubState[self->stateLevel];
    if ( substate == STATE_EXPOSED_NONCOMBAT || substate == STATE_EXPOSED_FLASHBANGED )
    {
        if ( substate == STATE_EXPOSED_FLASHBANGED )
            Actor_SetSubState(self, STATE_EXPOSED_NONCOMBAT);
        if ( Actor_EnemyRecentlyVisible_SP(self, 1) )
            Actor_SetSubState(self, STATE_EXPOSED_COMBAT);
    }
    else if ( substate == STATE_EXPOSED_REACQUIRE_MOVE )
    {
        if ( !Actor_HasPath(self) || self->pPileUpActor || self->pCloseEnt.isDefined() )
            Actor_SetSubState(self, STATE_EXPOSED_COMBAT);
        if ( Actor_CanSeeEnemy(self) && Actor_Human_ClearShot_SP(self) )
        {
            Actor_SetSubState(self, STATE_EXPOSED_COMBAT);
            self->exposedStartTime = level.time;
        }
    }
}

static bool Actor_Human_NearPathEnd_SP(actor_s *self)
{
    if ( !Actor_HasPath(self) )
        return false;
    const int age = static_cast<int>(static_cast<unsigned int>(level.time)
        - static_cast<unsigned int>(self->Path.iPathTime));
    return age < 2000 && !Path_DistanceGreaterThan(&self->Path, 60.0f);
}

static void Actor_Human_ExposedNonCombat_SP(actor_s *self)
{
    const pathnode_t *prevClaimed = self->sentient->pClaimedNode;
    Actor_Human_FindPathToGoal_SP(self);
    if ( Actor_HasPath(self) )
    {
        self->pszDebugInfo = "noncombat_move";
        const float *pos = self->ent->r.currentOrigin;
        const float dz = pos[2] - self->Path.vFinalGoal[2];
        const float dx = pos[0] - self->Path.vFinalGoal[0];
        const float dy = pos[1] - self->Path.vFinalGoal[1];
        Actor_MoveAlongPathWithTeam(
            self, dz * dz + dx * dx + dy * dy >= self->fWalkDist * self->fWalkDist, true, true);

        ai_orient_mode_t mode = static_cast<ai_orient_mode_t>(ai_moveOrientMode->current.integer);
        if ( mode == AI_ORIENT_INVALID )
        {
            mode = prevClaimed && (prevClaimed->constant.spawnflags & 0x8000) != 0
                && Actor_Human_NearPathEnd_SP(self) && !self->arrivalInfo.animscriptOverrideRunTo
                ? AI_ORIENT_TO_GOAL : AI_ORIENT_TO_MOTION;
        }
        if ( Actor_IsAtGoal(self) && (!prevClaimed || (prevClaimed->constant.spawnflags & 0x8000) == 0) )
            mode = AI_ORIENT_TO_ENEMY_OR_MOTION;
        Actor_SetOrientMode(self, mode);
        return;
    }

    self->pszDebugInfo = "noncombat_stop";
    if ( !Actor_IsAtGoal(self) )
    {
        if ( Actor_GetTargetEntity(self) )
            Actor_Human_ExposedCombatAnim_SP(self);
        else
            Actor_AnimStop(self, Actor_GetStopAnim(self));
        Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY);
        return;
    }
    if ( prevClaimed && (prevClaimed->constant.spawnflags & 0x8000) != 0 )
    {
        Actor_AnimStop(self, Actor_GetStopAnim(self));
        Actor_SetOrientMode(self, AI_ORIENT_TO_GOAL);
        return;
    }
    Actor_Exposed_CheckCodeStop_SP(self);
    if ( Actor_GetTargetEntity(self) )
        Actor_Human_ExposedCombatAnim_SP(self);
    else
        Actor_AnimStop(self, Actor_GetStopAnim(self));

    const float goalYaw = self->codeGoal.ang[1];
    if ( goalYaw == 0.0f )
    {
        Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY);
        return;
    }
    self->bNotifyTurnDone = 1;
    self->ScriptOrient.eMode = AI_ORIENT_DONT_CHANGE;
    Actor_SetDesiredAngles(&self->ScriptOrient, 0.0f, goalYaw);
    self->codeGoal.ang[1] = 0.0f;
    self->scriptGoal.ang[1] = 0.0f;
}

actor_think_result_t __fastcall Actor_Human_Exposed_Think_SP(actor_s *self)
{
    self->pszDebugInfo = "exposed";
    if ( Actor_SP_Ext(self)->allowPitchAngle )
        Actor_OrientPitchToGround(self->ent, 1);
    if ( self->pGrenade.isDefined() && !self->flashBanged )
    {
        Actor_SetState(self, AIS_GRENADE_RESPONSE);
        return ACTOR_THINK_REPEAT;
    }
    if ( self->aiBadPlace && !self->flashBanged )
    {
        Actor_SetState(self, AIS_BADPLACE_FLEE);
        return ACTOR_THINK_REPEAT;
    }
    if ( Actor_SP_Ext(self)->turret )
    {
        if ( !Actor_SP_Ext(self)->turret->active )
        {
            Actor_SetState(self, AIS_TURRET);
            return ACTOR_THINK_REPEAT;
        }
        Actor_SP_Ext(self)->turret = NULL;
    }
    Actor_PreThink(self);
    Actor_Human_ExposedDecideSubState_SP(self);
    switch ( self->eSubState[self->stateLevel] )
    {
    case STATE_EXPOSED_COMBAT:
        self->pszDebugInfo = "exposed_combat";
        Actor_Human_FindPathToGoal_SP(self);
        if ( Actor_HasPath(self) && Actor_CanSeeEnemy(self) && Actor_Exposed_ShouldClearCombatPath_SP(self) )
            Actor_ClearPath(self);
        if ( Actor_HasPath(self) )
        {
            Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY_OR_MOTION);
            Actor_MoveAlongPathWithTeam(self, true, true, true);
        }
        else
            Actor_Human_ExposedCombat_SP(self);
        break;
    case STATE_EXPOSED_NONCOMBAT:
        Actor_Human_ExposedNonCombat_SP(self);
        break;
    case STATE_EXPOSED_REACQUIRE_MOVE:
        self->pszDebugInfo = "exposed_reacquire_move";
        Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY_OR_MOTION_SIDESTEP);
        Actor_MoveAlongPathWithTeam(self, true, false, true);
        break;
    case STATE_EXPOSED_FLASHBANGED:
        self->pszDebugInfo = "exposed_flashbanged";
        Actor_Exposed_FlashBanged(self);
        break;
    default: break;
    }
    Actor_PostThink(self);
    return ACTOR_THINK_DONE;
}


// ---------------------------------------------------------------- turret.cpp

static team_t Actor_TurretOpposingTeam_SP(team_t team)
{
    static const team_t opposing[6] = { TEAM_FREE, TEAM_ALLIES, TEAM_AXIS, TEAM_FREE, TEAM_FREE, TEAM_FREE };
    return opposing[team];
}

static bool Actor_ChainNodeAvailable_SP(actor_s *self, const pathnode_t *node)
{
    const int teams = ~(1 << Actor_TurretOpposingTeam_SP(self->sentient->eTeam));
    for (actor_s *other = Actor_FirstActor(teams); other; other = Actor_NextActor(other, teams))
        if (other != self && Actor_SP_Ext(other)->chainNode == node)
            return false;
    return true;
}

static void Actor_ChainSelect_SP(pathnode_t *candidate, pathnode_t **selected, unsigned int *count)
{
    if (!*selected || candidate->constant.wChainDepth > (*selected)->constant.wChainDepth)
    {
        *selected = candidate;
        *count = 1;
    }
    else if (candidate->constant.wChainDepth == (*selected)->constant.wChainDepth)
    {
        ++*count;
        if (static_cast<unsigned int>(G_rand()) * *count <= 0x7fffU)
            *selected = candidate;
    }
}

static pathnode_t *Actor_ChainForward_SP(int minDepth, int maxDepth, pathnode_t *node, actor_s *self)
{
    PathData &path = gameWorldCurrent->path;
    const short nodeIndex = static_cast<short>(node - path.nodes);
    const int limit = node->constant.wChainDepth + 1 < maxDepth ? node->constant.wChainDepth + 1 : maxDepth;
    pathnode_t *selected = NULL;
    unsigned int count = 0;
    for (unsigned int i = path.chainNodeForNode[nodeIndex] + 1; i < path.chainNodeCount; ++i)
    {
        pathnode_t *candidate = path.nodes + path.nodeForChainNode[i];
        if (candidate->constant.wChainId != node->constant.wChainId || candidate->constant.wChainDepth > limit)
            break;
        if (candidate->constant.wChainParent != nodeIndex)
            continue;
        if (candidate->constant.wChainDepth < maxDepth)
        {
            pathnode_t *child = Actor_ChainForward_SP(minDepth, maxDepth, candidate, self);
            if (child)
                Actor_ChainSelect_SP(child, &selected, &count);
        }
        if ((candidate->constant.wChainDepth == maxDepth || (!selected && candidate->constant.wChainDepth >= minDepth))
            && Path_CanClaimNode(candidate, self->sentient) && Actor_ChainNodeAvailable_SP(self, candidate))
            Actor_ChainSelect_SP(candidate, &selected, &count);
    }
    return selected;
}

static pathnode_t *Actor_ChainAlternateForward_SP(int minDepth, int maxDepth, pathnode_t *node, actor_s *self)
{
    PathData &path = gameWorldCurrent->path;
    const short nodeIndex = static_cast<short>(node - path.nodes);
    pathnode_t *selected = NULL;
    unsigned int count = 0;
    for (unsigned int i = path.chainNodeForNode[nodeIndex] + 1; i < path.chainNodeCount; ++i)
    {
        pathnode_t *candidate = path.nodes + path.nodeForChainNode[i];
        if (candidate->constant.wChainId != node->constant.wChainId || candidate->constant.wChainDepth > maxDepth)
            break;
        if (candidate->constant.wChainParent == nodeIndex)
            return NULL;
        if (candidate->constant.wChainDepth >= minDepth && Path_CanClaimNode(candidate, self->sentient)
            && Actor_ChainNodeAvailable_SP(self, candidate))
            Actor_ChainSelect_SP(candidate, &selected, &count);
    }
    return selected;
}

static pathnode_t *Actor_ChainBackward_SP(int maxDepth, int minDepth, pathnode_t *node, actor_s *self)
{
    while (node->constant.wChainDepth > maxDepth)
    {
        if (node->constant.wChainParent < 0)
            return NULL;
        node = gameWorldCurrent->path.nodes + node->constant.wChainParent;
    }
    while (node->constant.wChainDepth >= minDepth)
    {
        if (Path_CanClaimNode(node, self->sentient) && Actor_ChainNodeAvailable_SP(self, node))
            return node;
        if (node->constant.wChainParent < 0)
            break;
        node = gameWorldCurrent->path.nodes + node->constant.wChainParent;
    }
    return NULL;
}

static pathnode_t *Actor_ChainOutside_SP(int minDepth, int maxDepth, pathnode_t *root, actor_s *self, bool onlyFreeTime)
{
    PathData &path = gameWorldCurrent->path;
    int closest = 0x7fffffff;
    pathnode_t *selected = NULL;
    for (unsigned int i = path.chainNodeForNode[static_cast<short>(root - path.nodes)]; i < path.chainNodeCount; ++i)
    {
        pathnode_t *candidate = path.nodes + path.nodeForChainNode[i];
        if (candidate->constant.wChainId != root->constant.wChainId)
            break;
        const int depth = candidate->constant.wChainDepth;
        if (onlyFreeTime && level.time > candidate->dynamic.iFreeTime)
            continue;
        const int distance = depth < minDepth ? minDepth - depth : (depth > maxDepth ? depth - maxDepth : 0);
        if ((!onlyFreeTime && !distance) || distance > closest)
            continue;
        if (Path_CanClaimNode(candidate, self->sentient) && Actor_ChainNodeAvailable_SP(self, candidate))
        {
            closest = distance;
            selected = candidate;
            if (depth > maxDepth)
                return selected;
        }
    }
    return selected;
}

static pathnode_t *Actor_SelectChainNode_SP(pathnode_t *nearest, int minOffset, int maxOffset, actor_s *self, short fallback)
{
    const int minDepth = nearest->constant.wChainDepth + minOffset;
    const int maxDepth = nearest->constant.wChainDepth + maxOffset;
    pathnode_t *old = Actor_SP_Ext(self)->chainNode;
    pathnode_t *selected;
    if (old && old->constant.wChainId == nearest->constant.wChainId)
    {
        const int depth = old->constant.wChainDepth;
        if (depth == maxDepth)
            return old;
        if (depth < maxDepth)
        {
            selected = Actor_ChainForward_SP(minDepth, maxDepth, old, self);
            if (selected)
                return selected;
            selected = Actor_ChainAlternateForward_SP(minDepth, maxDepth, old, self);
            if (selected)
                return selected;
            if (depth >= minDepth)
                return old;
        }
        if (!fallback)
            return old;
        if (depth >= minDepth)
        {
            selected = Actor_ChainBackward_SP(maxDepth, minDepth, old, self);
            if (selected)
                return selected;
        }
    }
    if (maxOffset > 0)
    {
        selected = Actor_ChainForward_SP(minDepth, maxDepth, nearest, self);
        if (selected)
            return selected;
    }
    if (minOffset <= 0)
    {
        selected = Actor_ChainBackward_SP(maxDepth, minDepth, nearest, self);
        if (selected)
            return selected;
    }
    pathnode_t *root = nearest;
    while (root->constant.wChainParent >= 0)
        root = gameWorldCurrent->path.nodes + root->constant.wChainParent;
    if (root->constant.wChainDepth < maxDepth)
    {
        selected = Actor_ChainForward_SP(minDepth, maxDepth, root, self);
        if (selected)
            return selected;
    }
    if (old && old->constant.wChainId == nearest->constant.wChainId)
        return old;
    selected = Actor_ChainOutside_SP(minDepth, maxDepth, root, self, false);
    if (selected)
        return selected;
    return old ? NULL : Actor_ChainOutside_SP(minDepth, maxDepth, root, self, true);
}

static pathnode_t *Sentient_ActualChainPos_SP(sentient_s *sentient)
{
    if (sentient->iActualChainPosTime != level.time)
    {
        sentient->iActualChainPosTime = level.time;
        const short chain = sentient->pActualChainPos ? sentient->pActualChainPos->constant.wChainId : 0;
        pathnode_t *nearest = NULL;
        float closest = FLT_MAX;
        PathData &path = gameWorldCurrent->path;
        for (unsigned int i = 0; i < path.chainNodeCount; ++i)
        {
            pathnode_t *node = path.nodes + path.nodeForChainNode[i];
            const float x = node->constant.vOrigin[0] - sentient->ent->r.currentOrigin[0];
            const float y = node->constant.vOrigin[1] - sentient->ent->r.currentOrigin[1];
            const float z = node->constant.vOrigin[2] - sentient->ent->r.currentOrigin[2];
            const float distance = x * x + z * z + y * y;
            if (node->constant.wChainId == chain && distance < closest)
            {
                closest = distance;
                nearest = node;
            }
        }
        if (nearest)
            sentient->pActualChainPos = nearest;
    }
    return sentient->pActualChainPos;
}

static void Actor_FollowChain_SP(actor_s *self, sentient_s *target, int minOffset, int maxOffset)
{
    if (Actor_SP_Ext(self)->chainNode && !self->sentient->pClaimedNode && !Path_CanClaimNode(Actor_SP_Ext(self)->chainNode, self->sentient))
        Actor_SP_Ext(self)->chainNode = NULL;
    pathnode_t *nearest = Sentient_ActualChainPos_SP(target);
    if (!nearest)
    {
        const float *a = self->ent->r.currentOrigin;
        const float *b = target->ent->r.currentOrigin;
        Com_Error(ERR_DROP, "\x15Sentient %s at (%.0f %.0f %.0f) is following the sentient %s at (%.0f %.0f %.0f) that is not on a friendly chain",
            SL_ConvertToString(self->ent->classname, SCRIPTINSTANCE_SERVER), a[0], a[1], a[2],
            SL_ConvertToString(target->ent->classname, SCRIPTINSTANCE_SERVER), b[0], b[1], b[2]);
        return;
    }
    if (Actor_SP_Ext(self)->chainNode && Actor_SP_Ext(self)->chainNode->constant.wChainId == nearest->constant.wChainId)
    {
        const int offset = Actor_SP_Ext(self)->chainNode->constant.wChainDepth - nearest->constant.wChainDepth;
        if (offset >= minOffset && offset <= maxOffset)
        {
            float origin[3];
            Sentient_GetOrigin(self->sentient, origin);
            const float x = origin[0] - Actor_SP_Ext(self)->chainNode->constant.vOrigin[0];
            const float y = origin[1] - Actor_SP_Ext(self)->chainNode->constant.vOrigin[1];
            const float z = origin[2] - Actor_SP_Ext(self)->chainNode->constant.vOrigin[2];
            if (x * x + z * z + y * y <= 4096.0f)
                return;
        }
    }
    Actor_SP_Ext(self)->chainNode = Actor_SelectChainNode_SP(nearest, minOffset, maxOffset, self, Actor_SP_Ext(self)->chainFallback);
}

void Actor_UpdateEnemyGoal_SP(actor_s *self)
{
    sentient_s *target = self->scriptGoalEnt.isDefined() ? self->scriptGoalEnt.ent()->sentient : NULL;
    if (target && target->eTeam != Actor_TurretOpposingTeam_SP(self->sentient->eTeam))
    {
        if (target->ent->client && target->pActualChainPos)
        {
            for (int i = 0; i < level.numConnectedClients; ++i)
            {
                const gclient_s &client = level.clients[i];
                if (client.sess.connected != CON_CONNECTED || client.sess.sessionState != SESS_STATE_PLAYING)
                    continue;
                sentient_s *candidate = level.gentities[i].sentient;
                if (candidate && candidate->pActualChainPos
                    && candidate->pActualChainPos->constant.wChainId == target->pActualChainPos->constant.wChainId
                    && candidate->pActualChainPos->constant.wChainDepth > target->pActualChainPos->constant.wChainDepth)
                    target = candidate;
            }
        }
        if (Actor_SP_Ext(self)->followMin <= Actor_SP_Ext(self)->followMax)
        {
            Actor_FollowChain_SP(self, target, Actor_SP_Ext(self)->followMin, Actor_SP_Ext(self)->followMax);
            if (Actor_SP_Ext(self)->chainNode && !self->sentient->pClaimedNode && Path_CanClaimNode(Actor_SP_Ext(self)->chainNode, self->sentient)
                && !Actor_KeepClaimedNode(self))
                Sentient_ClaimNode(self->sentient, Actor_SP_Ext(self)->chainNode);
            return;
        }
    }
    else if (target)
        Actor_UpdateLastKnownPos(self, target);
    Actor_SP_Ext(self)->chainNode = NULL;
}

static float Actor_TurretTagYaw_SP(const float *direction)
{
    if (direction[0] == 0.0f && direction[1] == 0.0f)
        return 0.0f;
    return static_cast<float>(atan2(static_cast<double>(direction[1]), static_cast<double>(direction[0]))) * 57.295776f;
}

static bool Actor_TurretPointNearGoal_SP(const float *point, const actor_goal_s *goal, float buffer)
{
    const float z = point[2] - goal->pos[2];
    const float y = goal->pos[1] - point[1], x = goal->pos[0] - point[0];
    const float radius = goal->radius + buffer;
    return z * z <= goal->height * goal->height && y * y + x * x <= radius * radius;
}

static void Actor_TurretAnimClear_SP(gentity_s *ent, XAnimTree_s *tree, unsigned int index)
{
    const int command = G_StoreAnimCommand_SP(ent, tree, 2, index, 0, 0.0f, 0.0f, 1.0f, 1);
    XAnimClearTreeGoalWeightsStrict(tree, index, 0.0f, command);
}

static void Actor_TurretAnimWeight_SP(gentity_s *ent, DObj *obj, XAnimTree_s *tree, unsigned int index, float weight)
{
    const int command = G_StoreAnimCommand_SP(ent, tree, 3, index, 0, weight, 0.0f, 1.0f, 0);
    XAnimSetGoalWeight(obj, index, weight, 0.0f, 1.0f, 0, 0, 0, command);
}

static bool Actor_TurretMovePointError_SP(float *point, float *error, float step)
{
    const float lengthSq = error[0] * error[0] + error[1] * error[1] + error[2] * error[2];
    if (lengthSq == 0.0f)
        return false;
    int bits;
    memcpy(&bits, &lengthSq, sizeof(bits));
    bits = 0x5f3759df - (bits >> 1);
    float estimate;
    memcpy(&estimate, &bits, sizeof(estimate));
    const float ratio = (1.5f - lengthSq * 0.5f * estimate * estimate) * estimate * step;
    if (ratio < 1.0f)
    {
        float oldPoint[3], oldError[3];
        Vec3Copy(point, oldPoint);
        Vec3Copy(error, oldError);
        for (int i = 0; i < 3; ++i)
        {
            point[i] = oldError[i] * ratio + oldPoint[i];
            error[i] = (oldPoint[i] + oldError[i]) - point[i];
        }
    }
    else
    {
        Vec3Add(point, error, point);
        Vec3Clear(error);
    }
    return true;
}

static void Actor_TurretAnglesError_SP(float *angles, float *error, float step)
{
    for (int i = 0; i < 3; ++i)
    {
        if (error[i] == 0.0f)
            continue;
        if (error[i] > step)
        {
            error[i] -= step;
            angles[i] = AngleNormalize360(angles[i] + step);
        }
        else if (error[i] < -step)
        {
            error[i] += step;
            angles[i] = AngleNormalize360(angles[i] - step);
        }
        else
        {
            angles[i] += error[i];
            error[i] = 0.0f;
        }
    }
}

static actor_think_result_t Actor_TurretAbort_SP(actor_s *self, const char *message)
{
    Com_PrintWarning(18, "%s", message);
    Actor_ClearTurret_SP(self);
    Actor_SetState(self, AIS_EXPOSED);
    return ACTOR_THINK_REPEAT;
}

actor_think_result_t Actor_TurretPositionAndBlend_SP(actor_s *self)
{
    gentity_s *turret = Actor_SP_Ext(self)->turret;
    gentity_s *ent = self->ent;
    const DObjAnimMat *weapon = G_DObjGetLocalTagMatrix(turret, scr_const.tag_weapon);
    if (!weapon)
        return Actor_TurretAbort_SP(self, "WARNING: aborting turret behavior since 'tag_weapon' does not exist\n");
    if (!Actor_SP_Ext(self)->hasTurretAnim)
        return Actor_TurretAbort_SP(self, "WARNING: aborting turret behavior since no turret animation specified\n");
    const unsigned int base = Actor_SP_Ext(self)->turretAnimIndex;
    const WeaponDef *def = BG_GetWeaponDef(turret->s.weapon);
    float axis[3][3];
    ConvertQuatToMat(weapon, axis);
    const float localYaw = Actor_TurretTagYaw_SP(axis[0]);
    const float height = ent->tagInfo->axis[3][2] - weapon->trans[2];
    XAnimTree_s *tree = G_GetActorAnimTree(self);
    const XAnim_s *anims = XAnimGetAnims(tree);
    const unsigned int verticalCount = XAnimGetNumChildren(anims, base);
    if (!verticalCount)
        Com_Error(ERR_DROP, "\x15" "anim '%s' has no children", XAnimGetAnimDebugName(anims, base));
    DObj *obj = Com_GetServerDObj(ent->s.number);
    unsigned int i = 0, horizontal = 0, previousHorizontal = 0, vertical = 0, leaf1 = 0, leaf2 = 0;
    float blend = 0.0f, previousBlend = 0.0f, previousZ = 0.0f, rotation[2], delta[3];
    do
    {
        vertical = XAnimGetChildAt(anims, base, verticalCount - 1 - i);
        const unsigned int count = XAnimGetNumChildren(anims, vertical);
        if (!count)
            Com_Error(ERR_DROP, "\x15" "anim '%s' has no children", XAnimGetAnimDebugName(anims, vertical));
        blend = localYaw / def->fAnimHorRotateInc + static_cast<float>(count) * 0.5f;
        if (blend < 0.0f)
            blend = 0.0f;
        else if (blend >= static_cast<float>(count - 1))
            blend = static_cast<float>(count - 1);
        horizontal = static_cast<unsigned int>(blend);
        blend -= static_cast<float>(horizontal);
        leaf1 = XAnimGetChildAt(anims, vertical, horizontal);
        XAnimGetAbsDelta(anims, leaf1, rotation, delta, 0.0f);
        if (blend != 0.0f)
        {
            float other[3];
            leaf2 = XAnimGetChildAt(anims, vertical, horizontal + 1);
            XAnimGetAbsDelta(anims, leaf2, rotation, other, 0.0f);
            for (int j = 0; j < 3; ++j)
                delta[j] = (other[j] - delta[j]) * blend + delta[j];
        }
        if (height <= delta[2])
            break;
        previousHorizontal = horizontal;
        previousBlend = blend;
        previousZ = delta[2];
        ++i;
    } while (i < verticalCount);
    Actor_TurretAnimClear_SP(ent, tree, base);
    Actor_TurretAnimWeight_SP(ent, obj, tree, leaf1, 1.0f - blend);
    if (blend != 0.0f)
        Actor_TurretAnimWeight_SP(ent, obj, tree, leaf2, blend);
    TurretInfo *info = turret->pTurretInfo;
    const bool settled = (info->flags & 0x20) && info->originError[0] == 0.0f
        && info->originError[1] == 0.0f && info->originError[2] == 0.0f;
    if (i == 0 || i == verticalCount)
    {
        const DObjAnimMat *aim = G_DObjGetLocalTagMatrix(turret, scr_const.tag_aim);
        if (!aim)
            return Actor_TurretAbort_SP(self, "WARNING: aborting turret behavior since 'tag_aim' does not exist\n");
        if (!settled)
            info->flags &= ~0x200;
        else
        {
            const float x = weapon->trans[0] - aim->trans[0], y = weapon->trans[1] - aim->trans[1];
            const float distance = sqrtf(x * x + y * y);
            float oldLine[2] = { distance, weapon->trans[2] - aim->trans[2] };
            float newLine[2] = { distance, (ent->tagInfo->axis[3][2] - delta[2]) - aim->trans[2] };
            Vec2Normalize(oldLine);
            Vec2Normalize(newLine);
            const float dot = newLine[1] * oldLine[1] + newLine[0] * oldLine[0];
            float angle = 90.0f;
            if (dot >= 0.0f)
                angle = dot <= 1.0f ? static_cast<float>(acos(static_cast<double>(dot))) * 57.295776f : 0.0f;
            float aimAngles[3];
            UnitQuatToAngles(aim->quat, aimAngles);
            const float pitch = aimAngles[0] > 180.0f ? aimAngles[0] - 360.0f : aimAngles[0];
            if (i == 0)
            {
                info->pitchCap = pitch - angle;
                info->flags = (info->flags & ~0x400) | 0x200;
            }
            else
            {
                info->pitchCap = pitch + angle;
                info->flags |= 0x600;
            }
        }
        self->pszDebugInfo = info->flags & 2 ? "auto_turret EXCEEDED ANIM PITCH" : "manual_turret EXCEEDED ANIM PITCH";
        Actor_TurretAnimWeight_SP(ent, obj, tree, vertical, 1.0f);
    }
    else
    {
        if (!settled)
            info->flags &= ~0x200;
        else if (info->flags & 0x200)
        {
            if (info->flags & 0x400)
            {
                info->pitchCap -= 0.1f;
                if (!(info->arcmin[0] < info->pitchCap))
                    info->flags &= ~0x200;
            }
            else
            {
                info->pitchCap += 0.1f;
                if (!(info->pitchCap < info->arcmax[0]))
                    info->flags &= ~0x200;
            }
        }
        const float heightBlend = (height - previousZ) / (delta[2] - previousZ);
        Actor_TurretAnimWeight_SP(ent, obj, tree, vertical, heightBlend);
        const unsigned int previous = XAnimGetChildAt(anims, base, verticalCount - i);
        Actor_TurretAnimWeight_SP(ent, obj, tree, previous, 1.0f - heightBlend);
        Actor_TurretAnimWeight_SP(ent, obj, tree, XAnimGetChildAt(anims, previous, previousHorizontal), 1.0f - previousBlend);
        if (previousBlend != 0.0f)
            Actor_TurretAnimWeight_SP(ent, obj, tree, XAnimGetChildAt(anims, previous, previousHorizontal + 1), previousBlend);
    }
    XAnimCalcAbsDelta(obj, base, rotation, delta);
    VectorAngleMultiply(delta, localYaw);
    float local[4][3], turretAxis[4][3], world[4][3], origin[3], angles[3];
    YawToAxis(static_cast<float>(RotationToYaw(rotation)) + localYaw, local);
    Vec3Add(weapon->trans, delta, local[3]);
    AnglesToAxis(turret->r.currentAngles, turretAxis);
    Vec3Copy(turret->r.currentOrigin, turretAxis[3]);
    MatrixMultiply43(local, turretAxis, world);
    AxisToAngles(world, angles);
    Vec3Copy(world[3], origin);
    if (!(info->flags & 0x20))
    {
        info->flags |= 0x20;
        if (level.initializing)
        {
            Vec3Copy(ent->r.currentOrigin, origin);
            Vec3Copy(ent->r.currentAngles, angles);
            Vec3Clear(info->originError);
            Vec3Clear(info->anglesError);
        }
        else
        {
            Vec3Sub(ent->r.currentOrigin, origin, info->originError);
            AnglesSubtract(ent->r.currentAngles, angles, info->anglesError);
        }
    }
    Actor_TurretMovePointError_SP(origin, info->originError, 3.0f);
    Actor_TurretAnglesError_SP(angles, info->anglesError, 27.0f);
    Vec3Copy(angles, ent->r.currentAngles);
    Actor_SetDesiredAngles(&self->CodeOrient, angles[0], angles[1]);
    Actor_SetLookAngles(self, angles[0], angles[1]);
    if (!turret->tagInfo)
    {
        self->Physics.ePhysicsType = AIPHYS_NORMAL_ABSOLUTE;
        self->Physics.vWishDelta[0] = origin[0] - ent->r.currentOrigin[0];
        self->Physics.vWishDelta[1] = origin[1] - ent->r.currentOrigin[1];
        self->Physics.vWishDelta[2] = 0.0f;
        Actor_DoMove(self);
        G_ActorTouch(ent, self->Physics.iNumTouch, self->Physics.iTouchEnts);
        G_CalcTagAxis(ent, 0);
        const float pitch = turret->s.lerp.u.turret.gunAngles[0], yaw = turret->s.lerp.u.turret.gunAngles[1];
        if (self->Physics.iHitEntnum != ENTITYNUM_NONE && level.time - self->iStateTime >= 1000
            && pitch >= info->arcmin[0] && pitch <= info->arcmax[0] && yaw >= info->arcmin[1] && yaw <= info->arcmax[1]
            && info->originError[0] == 0.0f && info->originError[1] == 0.0f && info->originError[2] == 0.0f
            && info->anglesError[0] == 0.0f && info->anglesError[1] == 0.0f && info->anglesError[2] == 0.0f)
        {
            gentity_s *obstacle = level.gentities + self->Physics.iHitEntnum;
            bool keep = false;
            if (!obstacle->sentient)
            {
                if (yaw < 0.0f)
                {
                    info->arcmin[1] += 1.0f;
                    keep = info->arcmin[1] <= 0.0f;
                    if (keep)
                        Com_PrintWarning(18, "WARNING: capping rightarc of turret at (%.2f, %.2f, %.2f) to %.2f\n",
                            turret->r.currentOrigin[0], turret->r.currentOrigin[1], turret->r.currentOrigin[2], -info->arcmin[1]);
                    else
                        info->arcmin[1] = 0.0f;
                }
                else
                {
                    info->arcmax[1] -= 1.0f;
                    keep = info->arcmax[1] >= 0.0f;
                    if (keep)
                        Com_PrintWarning(18, "WARNING: capping leftarc of turret at (%.2f, %.2f, %.2f) to %.2f\n",
                            turret->r.currentOrigin[0], turret->r.currentOrigin[1], turret->r.currentOrigin[2], info->arcmax[1]);
                    else
                        info->arcmax[1] = 0.0f;
                }
                if (!keep)
                    Com_PrintWarning(18, "WARNING: AI %d at (%.2f, %.2f, %.2f) with turret angles (%.2f, %.2f) detaching from turret due to obstruction\n",
                        ent->s.number, ent->r.currentOrigin[0], ent->r.currentOrigin[1], ent->r.currentOrigin[2], pitch, yaw);
            }
            if (!keep)
            {
                Actor_ClearTurret_SP(self);
                if (obstacle->client && (1 << obstacle->sentient->eTeam) & ~(1 << Actor_TurretOpposingTeam_SP(self->sentient->eTeam)))
                {
                    Scr_AddEntity(obstacle, SCRIPTINSTANCE_SERVER);
                    Scr_Notify(ent, scr_const.trigger, 1);
                }
                Actor_SetState(self, AIS_EXPOSED);
                return ACTOR_THINK_REPEAT;
            }
        }
    }
    else
    {
        Vec3Copy(origin, ent->r.currentOrigin);
        G_CalcTagAxis(ent, 1);
    }
    Vec3Clear(self->Physics.vVelocity);
    Vec3Clear(self->Physics.vWishDelta);
    return ACTOR_THINK_DONE;
}

bool Actor_GrenadeThreatSafe_SP(actor_s *self, const float *point)
{
    gentity_s *grenade = self->pGrenade.ent();
    const WeaponDef *def = BG_GetWeaponDef(grenade->s.weapon);
    if (static_cast<int>(def->projExplosion) == 2)
        return true;
    return G_CanDamage_SP(self->ent, point, grenade, Actor_SP_GrenadeLandingCache(grenade)->position,
        static_cast<float>(def->iExplosionRadius) * 1.1f, 1.0f, NULL, 0.0f, true, 0x802013) == 0;
}

static int Actor_TurretSightTrace_SP(const float *start, const float *end, int pass1, int pass2)
{
    col_context_t context(0x801803);
    context.mask &= ~0x10;
    context.passEntityNum0 = pass1;
    context.passEntityNum1 = pass2;
    int hit = 0;
    SV_SightTracePoint(&hit, start, end, &context);
    if (!hit && FX_GetClientVisibility(fx_serverVisClient, start, end) < 0.2f)
        return 1;
    return hit;
}

static bool Actor_TurretCandidateFarther_SP(const gentity_s *turret, const actor_s *self)
{
    const float x = self->ent->r.currentOrigin[0] - turret->r.currentOrigin[0];
    const float y = self->ent->r.currentOrigin[1] - turret->r.currentOrigin[1];
    const float oldX = self->ent->r.currentOrigin[0] - Actor_SP_Ext(self)->turret->r.currentOrigin[0];
    const float oldY = self->ent->r.currentOrigin[1] - Actor_SP_Ext(self)->turret->r.currentOrigin[1];
    return y * y + x * x > oldY * oldY + oldX * oldX;
}

static bool Actor_CanUseAutoTurret_SP(actor_s *self, gentity_s *turret)
{
    if (Actor_IsUsingTurret_SP(self) && Actor_SP_Ext(self)->turret != turret && !Actor_TurretCandidateFarther_SP(turret, self))
        return false;
    TurretInfo *info = turret->pTurretInfo;
    sentient_s *target = Actor_GetTargetSentient(self);
    if (!target)
        return true;
    const sentient_info_t &known = self->sentientInfo[target - level.sentients];
    if (level.time - known.lastKnownPosTime >= info->suppressTime)
        return true;
    float delta[3];
    Vec3Sub(target->ent->r.currentOrigin, turret->r.currentOrigin, delta);
    if (delta[2] * delta[2] + delta[1] * delta[1] + delta[0] * delta[0] >= info->maxRangeSquared)
        return true;
    const float driftX = known.vLastKnownPos[0] - target->ent->r.currentOrigin[0];
    const float driftY = known.vLastKnownPos[1] - target->ent->r.currentOrigin[1];
    if (driftY * driftY + driftX * driftX >= 4096.0f)
        return true;
    if (known.VisCache.bVisible)
    {
        float targetPos[3], muzzle[3], angles[2];
        Sentient_GetEyePosition(target, targetPos);
        if (turret_CanTargetSentient(turret, target, targetPos, muzzle, angles))
            return true;
    }
    else
    {
        float forward[3];
        AngleVectors(turret->r.currentAngles, forward, NULL, NULL);
        Vec3Normalize(delta);
        if (forward[1] * delta[1] + forward[2] * delta[2] + forward[0] * delta[0] >= info->forwardAngleDot)
            return true;
    }
    float weapon[3], aim[3], eye[3];
    if (!G_DObjGetWorldTagPos(turret, scr_const.tag_weapon, weapon)
        || !G_DObjGetWorldTagPos(turret, scr_const.tag_aim, aim))
        return false;
    float direction[2] = { weapon[0] - aim[0], weapon[1] - aim[1] };
    Vec2Normalize(direction);
    weapon[0] += direction[0] * 30.0f;
    weapon[1] += direction[1] * 30.0f;
    Sentient_GetEyePosition(target, eye);
    return Actor_TurretSightTrace_SP(weapon, eye, self->ent->s.number, target->ent->s.number) != 0;
}

bool __fastcall Actor_Turret_Start_SP(actor_s *self, ai_state_t previous)
{
    gentity_s *turret = Actor_SP_Ext(self)->turret;
    if (!turret || turret->active || !G_EntLinkTo(self->ent, turret, 0))
        return false;
    turret->active = true;
    turret->r.ownerNum.setEnt(self->ent);
    if (Scr_IsSystemActive(1, SCRIPTINSTANCE_SERVER))
        Scr_Notify(turret, scr_const.turretownerchange, 0);
    turret_ClearTargetEnt(turret);
    TurretInfo *info = turret->pTurretInfo;
    info->arcmin[1] = info->initialYawmin;
    info->arcmax[1] = info->initialYawmax;
    info->flags = (info->flags & ~0xe8) | 0x100;
    const int opponents = 1 << Actor_TurretOpposingTeam_SP(self->sentient->eTeam);
    for (sentient_s *enemy = Sentient_FirstSentient(opponents); enemy; enemy = Sentient_NextSentient(enemy, opponents))
        self->sentientInfo[enemy - level.sentients].iLastAttackMeTime = 0;
    if (previous != AIS_PAIN)
    {
        info->flags &= ~0x10;
        info->detachSentient.setSentient(NULL);
    }
    Actor_ClearKeepClaimedNode(self);
    Sentient_ClaimNode(self->sentient, NULL);
    Actor_ClearPath(self);
    return true;
}

void __fastcall Actor_Turret_Finish_SP(actor_s *self, ai_state_t next)
{
    if (!Actor_IsUsingTurret_SP(self))
        return;
    Actor_StopUseTurret_SP(self);
    if (self->sentient->pClaimedNode)
        Path_RelinquishNodeNow(self->sentient);
    if (next == AIS_DEATH)
        self->bDropWeapon = false;
}

void __fastcall Actor_Turret_Suspend_SP(actor_s *self, ai_state_t)
{
    if (Actor_IsUsingTurret_SP(self))
        Actor_StopUseTurret_SP(self);
}

void __fastcall Actor_Turret_Pain_SP(actor_s *self, gentity_s *attacker, int, const float *, int, const float *, hitLocation_t)
{
    if (!attacker->sentient || !Actor_IsUsingTurret_SP(self)
        || attacker->sentient->eTeam != Actor_TurretOpposingTeam_SP(self->sentient->eTeam))
        return;
    TurretInfo *info = Actor_SP_Ext(self)->turret->pTurretInfo;
    if (info->flags & 0x10)
        Actor_ClearTurret_SP(self);
    else
    {
        info->flags |= 0x10;
        info->detachSentient.setSentient(attacker->sentient);
    }
}

actor_think_result_t __fastcall Actor_Turret_Think_SP(actor_s *self)
{
    Actor_ClearPath(self);
    Actor_ClearPileUp(self);
    if (!Actor_IsUsingTurret_SP(self))
    {
        Actor_SP_Ext(self)->turret = NULL;
        Actor_SetState(self, AIS_EXPOSED);
        return ACTOR_THINK_REPEAT;
    }
    gentity_s *turret = Actor_SP_Ext(self)->turret;
    TurretInfo *info = turret->pTurretInfo;
    if (!Actor_EnemyPosRecentlyKnown_SP(self, 0))
        self->useEnemyGoal = false;
    if (!Actor_KeepClaimedNode(self))
    {
        Actor_UpdateEnemyGoal_SP(self);
        Actor_UpdateGoalPos(self);
    }
    if ((!(info->flags & 0x2000) && !Actor_TurretPointNearGoal_SP(turret->r.currentOrigin, &self->codeGoal, 92.0f))
        || !self->ent->tagInfo || self->ent->tagInfo->parent != turret || (info->flags & 0x80))
    {
        Actor_ClearTurret_SP(self);
        Actor_SetState(self, AIS_EXPOSED);
        return ACTOR_THINK_REPEAT;
    }
    if (self->pGrenade.isDefined() && !turret->tagInfo)
    {
        if (!Actor_GrenadeThreatSafe_SP(self, self->ent->r.currentOrigin))
        {
            Actor_ClearTurret_SP(self);
            Actor_SetState(self, AIS_GRENADE_RESPONSE);
            return ACTOR_THINK_REPEAT;
        }
        self->pGrenade.setEnt(NULL);
    }
    if (!self->flashBanged)
    {
        Actor_PreThink(self);
        if (info->state >= 0 && info->state <= 2)
        {
            static const char *states[2][3] = {
                { "manual_turret_idle", "manual_turret_firing_head", "manual_turret_firing_feet" },
                { "auto_turret_idle", "auto_turret_firing_head", "auto_turret_firing_feet" }
            };
            self->pszDebugInfo = states[(info->flags & 2) != 0][info->state];
        }
        scr_animscript_t *script = &Actor_SP_GetAnimScriptStorage(AI_SPECIES_HUMAN)->weapons[turret->s.weapon];
        if (!script->func)
            Com_Error(ERR_DROP, "\x15no script specified for weapon in fo '%s' being used by AI", BG_GetWeaponVariantDef(turret->s.weapon)->szInternalName);
        pathnode_t *node = Sentient_NearestNode(self->sentient);
        if (node && Path_CanClaimNode(node, self->sentient))
            Sentient_ClaimNode(self->sentient, node);
        Actor_SetAnimScript(self, script, AI_MOVE_STOP, AI_ANIM_MOVE_CODE, AI_ANIM_FUNCTION_STOP);
        if (Actor_IsUsingTurret_SP(self))
        {
            self->bUseGoalWeight = false;
            return Actor_TurretPositionAndBlend_SP(self);
        }
    }
    Actor_ClearTurret_SP(self);
    Actor_SetState(self, AIS_EXPOSED);
    return ACTOR_THINK_REPEAT;
}


// ---------------------------------------------------------------- actor_function_table.cpp

bool __fastcall Actor_CoverArrival_Start_SP(actor_s *self, ai_state_t)
{
  Actor_SetOrientMode(self, AI_ORIENT_DONT_CHANGE);
  self->eAnimMode = AI_ANIM_USE_BOTH_DELTAS_ZONLY_PHYSICS;
  self->bUseGoalWeight = true;
  return true;
}

void __fastcall Actor_CoverArrival_Finish_SP(actor_s *, ai_state_t)
{
}

bool __fastcall Actor_CoverArrival_Resume_SP(actor_s *, ai_state_t)
{
  return false;
}

actor_think_result_t __fastcall Actor_CoverArrival_Think_SP(actor_s *self)
{
  Actor_SetAnimScript(self, &g_animScriptTable[self->species]->cover_arrival,
      AI_MOVE_STOP, self->eAnimMode, AI_ANIM_FUNCTION_STOP);
  self->pushable = false;
  if (!Actor_IsAnimScriptAlive(self))
  {
    Actor_SetState(self, AIS_EXPOSED);
    Actor_SetAnimScript(self, Actor_GetStopAnim(self),
        AI_MOVE_STOP, AI_ANIM_MOVE_CODE, AI_ANIM_FUNCTION_STOP);
    Actor_ClearPath(self);
    return ACTOR_THINK_REPEAT;
  }
  self->pszDebugInfo = "cover_arrival";
  Actor_PreThink(self);
  float origin[3];
  float remainder[3];
  if (Vec3AddPartialOffset(self->ent->r.currentOrigin,
      self->arrivalInfo.animscriptOverrideOriginError, 0.25f, origin, remainder))
  {
    for (int i = 0; i < 3; ++i)
      self->ent->r.currentOrigin[i] = origin[i];
    for (int i = 0; i < 3; ++i)
      self->arrivalInfo.animscriptOverrideOriginError[i] = remainder[i];
  }
  Actor_UpdateOriginAndAngles(self);
  return ACTOR_THINK_DONE;
}

// ---------------------------------------------------------------- actor_grenade.cpp

void Actor_Grenade_Predict_SP(gentity_s *grenade)
{
    Actor_SP_PredictGrenadeLanding(grenade); // actor_zombie_exposed.cpp, the same function
}

static bool Actor_Grenade_Aware_SP(actor_s *self)
{
    if ( self->grenadeAwareness == 0.0f )
        return false;
    if ( Actor_GetTargetEntity(self) )
        return !(static_cast<float>(G_rand()) > self->grenadeAwareness * 32767.0f);
    return true;
}

static bool Actor_Grenade_Discard_SP(actor_s *self, gentity_s *grenade)
{
    if ( !Actor_HasPath(self)
        || Actor_PointAtGoal(self->ent->r.currentOrigin, &self->scriptGoal) )
        return false;
    const float *landing = Actor_SP_GrenadeLandingCache(grenade)->position;
    const float *origin = self->ent->r.currentOrigin;
    const float x = landing[0] - origin[0];
    const float y = landing[1] - origin[1];
    float length = sqrtf(x * x + y * y);
    if ( -length >= 0.0f )
        length = 1.0f;
    const float inverse = 1.0f / length;
    const float dot = self->Path.lookaheadDir[1] * (inverse * y)
        + self->Path.lookaheadDir[0] * (inverse * x);
    if ( dot < 0.0f )
        return true;
    if ( grenade->parent.isDefined() )
    {
        const sentient_s *parent = grenade->parent.ent()->sentient;
        if ( parent && parent->eTeam != Sentient_EnemyTeam(self->sentient->eTeam) )
            return false;
    }
    if ( !(dot > 0.7f) )
        return false;
    const double dx = static_cast<double>(origin[0]) - landing[0];
    const double dy = static_cast<double>(origin[1]) - landing[1];
    const double dz = static_cast<double>(origin[2]) - landing[2];
    return (dx * dx + dz * dz) + dy * dy > 100.0;
}

void Actor_Grenade_Ping_SP(actor_s *self, gentity_s *grenade)
{
    if ( self->flashBanged
        || (self->eState[self->stateLevel] == AIS_GRENADE_RESPONSE
            && self->eSubState[self->stateLevel] == STATE_GRENADE_THROWBACK) )
        return;
    if ( self->pGrenade.isDefined() )
    {
        const float *cached = Actor_SP_GrenadeLandingCache(self->pGrenade.ent())->position;
        if ( cached[0] != 0.0f || cached[1] != 0.0f || cached[2] != 0.0f )
            return;
    }
    if ( BG_GetWeaponDef(grenade->s.weapon)->bNoPing || !Actor_Grenade_Aware_SP(self) )
        return;
    self->pGrenade.setEnt(grenade);
    if ( grenade->parent.isDefined() )
    {
        const sentient_s *parent = grenade->parent.ent()->sentient;
        if ( parent && parent->eTeam == Sentient_EnemyTeam(self->sentient->eTeam) )
        {
            Scr_AddEntity(grenade, SCRIPTINSTANCE_SERVER);
            Scr_Notify(self->ent, scr_const.grenadedanger, 1);
        }
    }
    Actor_Grenade_Predict_SP(grenade);
    if ( Actor_Grenade_Discard_SP(self, grenade) )
        self->pGrenade.setEnt(NULL);
    else
    {
        float eye[3];
        Sentient_GetEyePosition(self->sentient, eye);
        if ( Actor_GrenadeThreatSafe_SP(self, eye) )
            self->pGrenade.setEnt(NULL);
    }
}

static int Actor_Grenade_FindAway_SP(actor_s *self, const float *danger, float radius,
    const float *avoidNormal, float avoidDist, bool suppression, int negotiation)
{
    Actor_ClearPath(self);
    float normal[5][2], dist[5];
    int planes = suppression ? Actor_GetSuppressionPlanes_SP(self, normal, dist) : 0;
    if ( avoidDist != 0.0f )
    {
        normal[planes][0] = avoidNormal[0];
        normal[planes][1] = avoidNormal[1];
        dist[planes++] = avoidDist;
    }
    return Path_FindAwayNotCrossPlanes_SP(&self->Path, self->sentient->eTeam,
        self->ent->r.currentOrigin, danger, radius, normal, dist, planes, negotiation);
}

static int Actor_Grenade_FindEscape_SP(actor_s *self, const float *danger,
    float radius, int negotiation)
{
    Actor_ClearPath(self);
    return Path_FindEscape_SP(&self->Path, self->sentient->eTeam,
        self->ent->r.currentOrigin, danger, radius, negotiation);
}


static bool Actor_Grenade_CanThrow_SP(actor_s *self, const float *target, unsigned weapon)
{
    const float distanceSq = static_cast<float>(BG_GetWeaponDef(weapon)->iExplosionRadius) * 1.1f;
    const team_t enemy = Sentient_EnemyTeam(self->sentient->eTeam);
    const int teams = ~(1 << enemy);
    for ( sentient_s *other = Sentient_FirstSentient(teams); other;
        other = Sentient_NextSentient(other, teams) )
    {
        float origin[3];
        Sentient_GetOrigin(other, origin);
        const float z = target[2] - origin[2];
        const float x = target[0] - origin[0];
        const float y = target[1] - origin[1];
        if ( distanceSq >= (z * z + x * x) + y * y )
            return false;
    }
    return true;
}

static bool Actor_Grenade_FindHint_SP(const float *from, const float *target,
    unsigned, float *output)
{
    const float angle = (ai_debugGrenadeHintArc->current.value * 0.5f + 180.0f)
        * 0.01745329238474369f;
    const float limit = static_cast<float>(std::cos(static_cast<double>(angle)));
    float best = 3.4028234663852886e38f;
    int selected = -1;
    for ( int i = 0; i < (int)g_grenadeHintCount; ++i )
    {
        const float *hint = g_grenadeHints[i];
        if ( target[2] > hint[2] + 10.0f )
            continue;
        const float tx = hint[0] - target[0];
        const float ty = hint[1] - target[1];
        const float length = sqrtf(tx * tx + ty * ty);
        const float targetScale = 1.0f / (-length >= 0.0f ? 1.0f : length);
        const float targetX = targetScale * tx;
        const float targetY = targetScale * ty;
        if ( length > 192.0f )
            continue;
        const float fx = hint[0] - from[0];
        const float fy = hint[1] - from[1];
        const float fromLength = sqrtf(fy * fy + fx * fx);
        const float fromScale = 1.0f / (-fromLength >= 0.0f ? 1.0f : fromLength);
        const float dot = (fromScale * fx) * targetX + (fy * fromScale) * targetY;
        if ( dot > limit )
            continue;
        if ( best > length )
        {
            selected = i;
            best = length;
        }
    }
    if ( selected < 0 )
        return false;
    Vec3Copy(g_grenadeHints[selected], output);
    return true;
}

static bool Actor_Grenade_ValidateThrow_SP(actor_s *self, const float *start,
    const float *target, const float *velocity)
{
    col_context_t context(0x0280F091);
    context.passEntityNum0 = self->ent->s.number;
    const float gravity = bg_gravity->current.value;
    const float dz = start[2] - target[2];
    float apexTime, halfRise, halfFall;
    if ( velocity[2] > 0.0f )
    {
        const float inverse = 1.0f / gravity;
        apexTime = inverse * velocity[2];
        const float discriminant = (dz * inverse) * 2.0f + apexTime * apexTime;
        halfRise = apexTime * 0.5f;
        if ( 0.0f >= discriminant )
            return false;
        halfFall = sqrtf(discriminant) * 0.5f;
    }
    else
    {
        const float discriminant = (dz * gravity) * 2.0f + velocity[2] * velocity[2];
        apexTime = 0.0f;
        halfRise = 0.0f;
        if ( 0.0f >= discriminant )
            return false;
        halfFall = ((sqrtf(discriminant) + velocity[2]) / gravity) * 0.5f;
    }
    const float halfEndTime = halfFall + apexTime;
    const float endTime = halfEndTime + halfFall;
    if ( fabsf((velocity[0] * endTime + start[0]) - target[0]) > 0.1f
        || fabsf((velocity[1] * endTime + start[1]) - target[1]) > 0.1f )
        return false;

    const float mins[3] = { -1.0f, -1.0f, -1.0f };
    float maxs[3] = { 1.0f, 1.0f, 1.0f };
    float apex[3];
    int hitNum = 0;
    if ( apexTime > 0.0f )
    {
        maxs[2] = ((halfRise * halfRise) * gravity) * 0.125f + 1.0f;
        float rising[3] = { velocity[0] * halfRise + start[0],
            velocity[1] * halfRise + start[1],
            ((halfRise * halfRise) * gravity) * 1.5f + start[2] };
        SV_SightTraceCapsule(&hitNum, start, mins, maxs, rising, &context);
        if ( hitNum )
            return false;
        apex[0] = velocity[0] * apexTime + start[0];
        apex[1] = velocity[1] * apexTime + start[1];
        apex[2] = ((gravity * apexTime) * apexTime) * 0.5f + start[2];
        SV_SightTraceCapsule(&hitNum, rising, mins, maxs, apex, &context);
        if ( hitNum )
            return false;
    }
    else
        Vec3Copy(start, apex);
    maxs[2] = ((halfFall * halfFall) * gravity) * 0.125f + 1.0f;
    float falling[3] = { velocity[0] * halfEndTime + start[0],
        velocity[1] * halfEndTime + start[1],
        (velocity[2] - (halfEndTime * gravity) * 0.5f) * halfEndTime + start[2] };
    SV_SightTraceCapsule(&hitNum, apex, mins, maxs, falling, &context);
    if ( hitNum )
        return false;
    trace_t trace;
    G_TraceCapsule(&trace, falling, mins, maxs, target, self->ent->s.number,
        0x0280F091, &context);
    if ( trace.fraction == 1.0f )
        return true;
    const unsigned short hit = Trace_GetEntityHitId(&trace);
    if ( hit == ENTITYNUM_WORLD )
    {
        float point[3];
        for ( int i = 0; i < 3; ++i )
            point[i] = (target[i] - falling[i]) * trace.fraction + falling[i];
        const double x = static_cast<double>(target[0]) - point[0];
        const double y = static_cast<double>(target[1]) - point[1];
        const double z = static_cast<double>(target[2]) - point[2];
        if ( (x * x + z * z) + y * y < 16.0 )
            return true;
        return 900.0f > halfEndTime && trace.normal.vec.v[2] > 0.5f;
    }
    const sentient_s *sentient = g_entities[hit].sentient;
    return sentient && sentient->eTeam == Sentient_EnemyTeam(self->sentient->eTeam);
}

static bool Actor_Grenade_MinEnergy_SP(actor_s *self, const float *start,
    const float *target, float *velocity)
{
    const float x = target[0] - start[0];
    const float y = target[1] - start[1];
    const float z = target[2] - start[2];
    const float distance = sqrtf((y * y + x * x) + z * z);
    const float gravity = bg_gravity->current.value;
    if ( (z + distance) * gravity > 810000.0f )
        return false;
    const float time = sqrtf((distance / gravity) * 2.0f);
    const float inverse = 1.0f / time;
    velocity[0] = inverse * x;
    velocity[1] = inverse * y;
    velocity[2] = inverse * z + (time * gravity) * 0.5f;
    return Actor_Grenade_ValidateThrow_SP(self, start, target, velocity);
}

static bool Actor_Grenade_FixedSpeed_SP(actor_s *self, const float *start,
    const float *target, bool maxTime, float *velocity)
{
    const float x = target[0] - start[0];
    const float y = target[1] - start[1];
    const float z = target[2] - start[2];
    const float squared = (y * y + x * x) + z * z;
    if ( 1.0f > squared )
        return false;
    const float gravity = bg_gravity->current.value;
    const float energy = 810000.0f - gravity * z;
    const float discriminant = energy * energy - (gravity * gravity) * squared;
    if ( 0.0f > discriminant )
        return false;
    const float time = sqrtf((maxTime ? sqrtf(discriminant) + energy
        : energy - sqrtf(discriminant)) * 2.0f) / gravity;
    const float inverse = 1.0f / time;
    velocity[0] = inverse * x;
    velocity[1] = inverse * y;
    velocity[2] = inverse * z + (gravity * time) * 0.5f;
    return Actor_Grenade_ValidateThrow_SP(self, start, target, velocity);
}

static bool Actor_Grenade_Unlimited_SP(actor_s *self, const float *start,
    const float *target, float *velocity)
{
    const float x = target[0] - start[0];
    const float y = target[1] - start[1];
    const float z = target[2] - start[2];
    const float gravity = bg_gravity->current.value;
    const float distance = sqrtf((z * z + y * y) + x * x);
    const float time = sqrtf((distance * gravity) * 2.0f) / gravity;
    const float inverse = 1.0f / time;
    velocity[0] = inverse * x;
    velocity[1] = inverse * y;
    velocity[2] = (gravity * time) * 0.5f + inverse * z;
    return Actor_Grenade_ValidateThrow_SP(self, start, target, velocity);
}

static bool Actor_Grenade_HintArc_SP(actor_s *self, const float *start,
    const float *target, float *velocity)
{
    const float x = target[0] - start[0];
    const float y = target[1] - start[1];
    const float z = target[2] - start[2];
    const float targetLength = sqrtf(x * x + y * y);
    for ( unsigned i = 0; i < static_cast<unsigned>((int)g_grenadeHintCount); ++i )
    {
        const float *hint = g_grenadeHints[i];
        const float hx = hint[0] - start[0];
        const float hy = hint[1] - start[1];
        const float hz = hint[2] - start[2];
        if ( 0.0f > (hx * x + hy * y) + hz * z )
            continue;
        const float length = sqrtf(hy * hy + hx * hx);
        const float inverse = 1.0f / (-length >= 0.0f ? 1.0f : length);
        const float dirx = inverse * hx;
        const float diry = inverse * hy;
        if ( length >= targetLength || length == 0.0f )
            continue;
        float aligned[3] = { dirx * targetLength + start[0],
            diry * targetLength + start[1], target[2] };
        const float errorx = target[0] - aligned[0];
        const float errory = target[1] - aligned[1];
        if ( errory * errory + errorx * errorx > 36864.0f )
            continue;
        const float denominator = length * z - hz * targetLength;
        if ( denominator >= 0.0f )
            continue;
        const float coefficient = (bg_gravity->current.value / denominator) * -0.5f;
        const float horizontal = sqrtf((((targetLength - length) * length)
            * coefficient) * targetLength);
        const float vertical = (((hz * targetLength) * targetLength - (length * length) * z)
            / horizontal) * coefficient;
        if ( vertical * vertical + horizontal * horizontal > 810000.0f )
            continue;
        velocity[0] = dirx * horizontal;
        velocity[1] = diry * horizontal;
        velocity[2] = vertical;
        if ( Actor_Grenade_ValidateThrow_SP(self, start, aligned, velocity) )
            return true;
    }
    return false;
}

static void Actor_Grenade_AdjustTarget_SP(const float *start, const float *target,
    unsigned weapon, float *adjusted)
{
    const WeaponDef *definition = BG_GetWeaponDef(weapon);
    if ( definition->bProjImpactExplode )
    {
        Vec3Copy(target, adjusted);
        return;
    }
    float traceStart[3] = { target[0], target[1], target[2] + 1.0f };
    float traceEnd[3] = { target[0], target[1], target[2] - 1.0f };
    trace_t trace;
    G_MissileTrace(&trace, traceStart, traceEnd, ENTITYNUM_NONE, 0x811, weapon);
    const unsigned surface = trace.fraction == 1.0f ? 0 : (trace.sflags >> 20) & 63;
    const float parallel = definition->parallelBounce[surface];
    const float perpendicular = definition->perpendicularBounce[surface];
    const float scale = 1.0f - ((perpendicular - parallel) * 0.9397f + parallel);
    for ( int i = 0; i < 3; ++i )
        adjusted[i] = (target[i] - start[i]) * scale + start[i];
}

bool Actor_Grenade_GetMagicVelocity_SP(actor_s *self, const float *origin,
    const float *target, float *velocity)
{
    float adjusted[3];
    Actor_Grenade_AdjustTarget_SP(origin, target, self->iGrenadeWeaponIndex, adjusted);
    return Actor_Grenade_MinEnergy_SP(self, origin, adjusted, velocity)
        || Actor_Grenade_FixedSpeed_SP(self, origin, adjusted, false, velocity)
        || Actor_Grenade_FixedSpeed_SP(self, origin, adjusted, true, velocity)
        || Actor_Grenade_Unlimited_SP(self, origin, adjusted, velocity)
        || Actor_Grenade_HintArc_SP(self, origin, adjusted, velocity);
}

static void Actor_Grenade_ThrowStart_SP(actor_s *self, const float *origin,
    const float *armOffset, float *start)
{
    float axis[3][3];
    AnglesToAxis(self->ent->r.currentAngles, axis);
    for ( int i = 0; i < 3; ++i )
        start[i] = origin[i] + ((armOffset[0] * axis[0][i]
            + armOffset[1] * axis[1][i]) + armOffset[2] * axis[2][i]);
}

bool Actor_Grenade_CheckThrow_SP(actor_s *self, const float *origin,
    const float *armOffset, const float *target, unsigned method,
    float *start, float *velocity, float randomRange, bool allowHeld)
{
    if ( 0.0f >= bg_gravity->current.value )
        return false;
    if ( self->pGrenade.isDefined() && !allowHeld )
        return false;
    if ( !Actor_Grenade_CanThrow_SP(self, target, self->iGrenadeWeaponIndex) )
        return false;
    float randomized[3] = { target[0], target[1], target[2] };
    if ( randomRange != 0.0f )
    {
        randomized[0] = static_cast<float>(G_flrand(target[0] - randomRange,
            target[0] + randomRange));
        randomized[1] = static_cast<float>(G_flrand(target[1] - randomRange,
            target[1] + randomRange));
    }
    Actor_Grenade_ThrowStart_SP(self, origin, armOffset, start);
    trace_t trace;
    G_MissileTrace(&trace, start, randomized, ENTITYNUM_NONE, 0x811,
        self->iGrenadeWeaponIndex);
    float adjusted[3];
    if ( trace.fraction == 1.0f )
        Actor_Grenade_AdjustTarget_SP(start, randomized,
            self->iGrenadeWeaponIndex, adjusted);
    else if ( (int)g_grenadeHintCount
        && Actor_Grenade_FindHint_SP(start, target, method, adjusted) )
    {
        for ( int i = 0; i < 3; ++i )
            adjusted[i] = static_cast<float>(G_flrand(adjusted[i] - 15.0f,
                adjusted[i] + 15.0f));
    }
    else
        Vec3Copy(randomized, adjusted);
    const float x = adjusted[0] - start[0];
    const float y = adjusted[1] - start[1];
    const float z = adjusted[2] - start[2];
    if ( (z * z + x * x) + y * y == 0.0f )
        return false;
    if ( method == g_actorSpGrenadeMethod[0] )
        return Actor_Grenade_MinEnergy_SP(self, start, adjusted, velocity);
    if ( method == g_actorSpGrenadeMethod[1] )
        return Actor_Grenade_FixedSpeed_SP(self, start, adjusted, false, velocity);
    if ( method == g_actorSpGrenadeMethod[2] )
        return Actor_Grenade_FixedSpeed_SP(self, start, adjusted, true, velocity);
    if ( method == g_actorSpGrenadeMethod[3] )
        return Actor_Grenade_Unlimited_SP(self, start, adjusted, velocity);
    Scr_Error(va("checkGrenadeThrow: method must be 'min energy', 'min time', or 'max time' - value passed in was %s",
        SL_ConvertToString(method, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
    return false;
}

bool Actor_Grenade_CheckThrowEnemy_SP(actor_s *self, const float *origin,
    const float *armOffset, unsigned method, float *start, float *velocity,
    float randomRange, bool allowHeld)
{
    sentient_s *enemy = Actor_GetTargetSentient(self);
    if ( !enemy || 0.0f >= bg_gravity->current.value )
        return false;
    if ( self->pGrenade.isDefined() && !allowHeld )
        return false;
    float targetOrigin[3], targetVelocity[3], target[3];
    Sentient_GetOrigin(enemy, targetOrigin);
    Sentient_GetVelocity(enemy, targetVelocity);
    for ( int i = 0; i < 3; ++i )
        self->vGrenadeTargetPos[i] = target[i] = targetVelocity[i] + targetOrigin[i];
    self->bGrenadeTargetValid = true;
    Scr_SetString(&self->GrenadeTossMethod, method, SCRIPTINSTANCE_SERVER);
    return Actor_Grenade_CheckThrow_SP(self, origin, armOffset, target, method,
        start, velocity, randomRange, allowHeld);
}

void Actor_Grenade_Pickup_SP(actor_s *self)
{
    gentity_s *grenade = self->pGrenade.ent();
    const WeaponDef *definition = BG_GetWeaponDef(static_cast<unsigned char>(grenade->s.weapon));
    const char *model = XModelGetName(definition->worldModel[grenade->s.weaponModel]);
    G_EntDetach(self->ent, model, scr_const.tag_inhand);
    G_EntAttach(self->ent, const_cast<char *>(model), scr_const.tag_inhand, 0);
    if ( self->vGrenadeTossVel[0] != 0.0f || self->vGrenadeTossVel[1] != 0.0f )
        Actor_FaceVector(&self->CodeOrient, self->vGrenadeTossVel);
    Actor_SetOrientMode(self, AI_ORIENT_DONT_CHANGE);
    grenade->r.svFlags |= 1;
    grenade->s.lerp.pos.trType = TR_STATIONARY;
    grenade->parent.setEnt(self->ent);
}

static void Actor_Grenade_Detach_SP(actor_s *self)
{
    gentity_s *grenade = self->pGrenade.ent();
    const WeaponDef *definition = BG_GetWeaponDef(static_cast<unsigned char>(grenade->s.weapon));
    const char *model = XModelGetName(definition->worldModel[grenade->s.weaponModel]);
    G_EntDetach(self->ent, model, scr_const.tag_inhand);
    float position[3];
    G_DObjGetWorldTagPos(self->ent, scr_const.tag_inhand, position);
    Vec3Copy(position, grenade->r.currentOrigin);
    Vec3Copy(position, grenade->s.lerp.pos.trBase);
    for ( int i = 0; i < 3; ++i )
    {
        grenade->s.lerp.pos.trDelta[i] = 0.0f;
        Actor_SP_GrenadeLandingCache(grenade)->position[i] = 0.0f;
    }
    Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner = NULL;
    grenade->r.svFlags &= ~1;
}

void Actor_Grenade_Cleanup_SP(actor_s *self)
{
    if ( !self->pGrenade.isDefined() )
        return;
    gentity_s *grenade = self->pGrenade.ent();
    if ( Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner != self->ent )
        return;
    if ( grenade->r.svFlags & 1 )
    {
        Actor_Grenade_Detach_SP(self);
        G_InitGrenadeEntity(self->ent, grenade);
        G_InitGrenadeMovement(grenade, grenade->r.currentOrigin, vec3_origin,
            1, static_cast<WeapRotateType>(0));
        SV_LinkEntity(self->pGrenade.ent());
    }
    Actor_SP_GrenadeLandingCache(self->pGrenade.ent())->throwbackOwner = NULL;
}

void Actor_Grenade_Throw_SP(actor_s *self)
{
    if ( self->ent->health <= 0
        || (!self->pGrenade.isDefined() && !self->bGrenadeTossValid) )
    {
        self->bGrenadeTossValid = false;
        Scr_SetString(&self->GrenadeTossMethod, 0, SCRIPTINSTANCE_SERVER);
        return;
    }
    float start[3], velocity[3];
    bool valid = false;
    if ( self->bGrenadeTargetValid )
    {
        float hand[3];
        if ( !G_DObjGetWorldTagPos(self->ent, scr_const.tag_inhand, hand) )
        {
            Scr_Error(va("Missing tag [%s] on entity [%d] (%s)\n",
                SL_ConvertToString(scr_const.tag_inhand, SCRIPTINSTANCE_SERVER),
                self->ent->s.number,
                DObjGetName(Com_GetServerDObj(self->ent->s.number))),
                SCRIPTINSTANCE_SERVER);
            return;
        }
        valid = Actor_Grenade_CheckThrow_SP(self, hand, vec3_origin,
            self->vGrenadeTargetPos, self->GrenadeTossMethod, start, velocity,
            0.0f, true);
    }
    if ( !valid )
    {
        Vec3Copy(self->vGrenadeTossPos, start);
        Vec3Copy(self->vGrenadeTossVel, velocity);
    }
    if ( self->pGrenade.isDefined()
        && self->eState[self->stateLevel] == AIS_GRENADE_RESPONSE )
    {
        Actor_Grenade_Detach_SP(self);
        gentity_s *grenade = self->pGrenade.ent();
        gentity_s *owner = grenade->r.ownerNum.ent();
        G_InitGrenadeEntity(self->ent, grenade);
        G_InitGrenadeMovement(self->pGrenade.ent(), start, velocity,
            1, static_cast<WeapRotateType>(0));
        if ( owner && owner->client )
        {
            const float x = start[0] - owner->r.currentOrigin[0];
            const float y = start[1] - owner->r.currentOrigin[1];
            const float distance = sqrtf(y * y + x * x);
            const float speed = sqrtf(velocity[1] * velocity[1]
                + velocity[0] * velocity[0]);
            const float residual = static_cast<float>(grenade->nextthink - level.time)
                * 0.001f - distance / speed;
            if ( residual > 0.0f && residual < 1.0f )
                grenade->nextthink += 1000;
            else if ( residual < 0.0f && residual > -0.7f )
                grenade->nextthink -= 1000;
        }
    }
    else
    {
        if ( !self->iGrenadeWeaponIndex )
            Scr_Error(va("Actor [%s] doesn't have a grenade weapon set.",
                SL_ConvertToString(self->ent->classname, SCRIPTINSTANCE_SERVER)),
                SCRIPTINSTANCE_SERVER);
        const WeaponDef *definition = BG_GetWeaponDef(self->iGrenadeWeaponIndex);
        G_FireGrenade(self->ent, start, velocity, self->iGrenadeWeaponIndex,
            0, 1, definition->aiFuseTime);
        if ( self->iGrenadeAmmo > 0 )
            --self->iGrenadeAmmo;
    }
    self->bGrenadeTossValid = false;
    Scr_SetString(&self->GrenadeTossMethod, 0, SCRIPTINSTANCE_SERVER);
}

static bool Actor_Grenade_PathSegment_SP(float dx, float dy, const float *dir,
    float length, float radiusSq)
{
    const float cross = dy * dir[0] - dir[1] * dx;
    if ( !(radiusSq > cross * cross) )
        return false;
    const float along = dir[1] * dy + dir[0] * dx;
    if ( along < 0.0f )
        return radiusSq > dx * dx + dy * dy;
    if ( length >= along )
        return true;
    const float x = dir[0] * length + dx;
    const float y = dir[1] * length + dy;
    return radiusSq > x * x + y * y;
}

static bool Actor_Grenade_PathIntersects_SP(const path_t *path, const float *origin,
    const float *danger, float radiusSq)
{
    const float length = path->fLookaheadDist;
    const float ex = path->lookaheadDir[0] * length + origin[0];
    const float ey = path->lookaheadDir[1] * length + origin[1];
    const float dx = danger[0] - ex;
    const float dy = danger[1] - ey;
    const float cross = dy * path->lookaheadDir[0] - path->lookaheadDir[1] * dx;
    if ( radiusSq > cross * cross )
    {
        const float along = path->lookaheadDir[1] * dy + path->lookaheadDir[0] * dx;
        if ( along < 0.0f )
        {
            if ( radiusSq > dx * dx + dy * dy )
                return true;
        }
        else if ( length >= along )
            return true;
        else
        {
            const float y = origin[1] - danger[1];
            const float x = origin[0] - danger[0];
            if ( radiusSq > y * y + x * x )
                return true;
        }
    }
    if ( path->fLookaheadDistToNextNode != 0.0f )
    {
        const pathpoint_t *point = &path->pts[path->lookaheadNextNode];
        if ( Actor_Grenade_PathSegment_SP(danger[0] - point->vOrigPoint[0],
            danger[1] - point->vOrigPoint[1], point->fDir2D,
            path->fLookaheadDistToNextNode, radiusSq) )
            return true;
    }
    for ( int i = path->lookaheadNextNode - 1; i >= 0; --i )
    {
        const pathpoint_t *point = &path->pts[i];
        if ( Actor_Grenade_PathSegment_SP(danger[0] - point->vOrigPoint[0],
            danger[1] - point->vOrigPoint[1], point->fDir2D, point->fOrigLength, radiusSq) )
            return true;
    }
    return false;
}

static pathnode_t *Actor_Grenade_FindCover_SP(actor_s *self, const float *danger, float radius)
{
    Actor_HasPath(self);
    pathsort_t nodes[256];
    const int count = Path_NodesInCylinder(self->ent->r.currentOrigin, 512.0f, 80.0f,
        nodes, 256, 0x83ffcu);
    const float radiusSq = radius * radius;
    pathnode_t *best = NULL;
    float bestScore = 0.0f;
    for ( int i = 0; i < count; ++i )
    {
        pathnode_t *node = nodes[i].node;
        const float dx = node->constant.vOrigin[0] - danger[0];
        const float dy = node->constant.vOrigin[1] - danger[1];
        if ( dy * dy + dx * dx <= radiusSq )
        {
            const float eye = ((1u << node->constant.type) & 0x2020u)
                || (node->constant.spawnflags & 8u) ? 20.0f : 36.0f;
            if ( G_CanDamage_SP(self->ent, node->constant.vOrigin, NULL, danger, radius,
                1.0f, NULL, eye, false, 0x802013) )
                continue;
        }
        if ( !Actor_Human_CoverUsable_SP(self, node) )
            continue;
        const float score = Actor_Human_GrenadeCoverScore_SP(self, node);
        if ( score > bestScore )
        {
            bestScore = score;
            best = node;
        }
    }
    return best;
}

static float Actor_Grenade_AvoidPlane_SP(actor_s *self, float *normal)
{
    const gentity_s *target = Actor_GetTargetEntity(self);
    if ( !target )
        return 0.0f;
    const float *origin = self->ent->r.currentOrigin;
    const float *landing = Actor_SP_GrenadeLandingCache(self->pGrenade.ent())->position;
    normal[0] = target->r.currentOrigin[0] - origin[0];
    normal[1] = target->r.currentOrigin[1] - origin[1];
    const float x = target->r.currentOrigin[0] - landing[0];
    const float y = target->r.currentOrigin[1] - landing[1];
    const float lengthSq = normal[0] * normal[0] + normal[1] * normal[1];
    const float *point = normal[0] * x + normal[1] * y > lengthSq ? origin : landing;
    const float dot = point[1] * normal[1] + point[0] * normal[0];
    float distance = sqrtf(lengthSq) * 15.0f + dot;
    if ( dot > distance )
    {
        normal[0] = -normal[0];
        normal[1] = -normal[1];
        distance = -distance;
    }
    return distance;
}

static float s_grenadeHintSortOrigin[3];

static int Actor_Grenade_HintCompare_SP(const void *left, const void *right)
{
    const float *a = static_cast<const float *>(left);
    const float *b = static_cast<const float *>(right);
    const float ax = a[0] - s_grenadeHintSortOrigin[0];
    const float ay = a[1] - s_grenadeHintSortOrigin[1];
    const float az = a[2] - s_grenadeHintSortOrigin[2];
    const float bx = b[0] - s_grenadeHintSortOrigin[0];
    const float by = b[1] - s_grenadeHintSortOrigin[1];
    const float bz = b[2] - s_grenadeHintSortOrigin[2];
    const float da = (ax * ax + az * az) + ay * ay;
    const float db = (bz * bz + bx * bx) + by * by;
    return db > da ? -1 : da > db ? 1 : 0;
}

static bool Actor_Grenade_FallbackHint_SP(actor_s *self, const float *origin, float *velocity)
{
    if ( !(int)g_grenadeHintCount )
        return false;
    Vec3Copy(origin, s_grenadeHintSortOrigin);
    qsort(g_grenadeHints, (int)g_grenadeHintCount, sizeof(g_grenadeHints[0]),
        Actor_Grenade_HintCompare_SP);
    for ( unsigned int i = 0; i < static_cast<unsigned int>((int)g_grenadeHintCount); ++i )
    {
        const float *hint = g_grenadeHints[i];
        const float x = hint[0] - origin[0];
        const float y = hint[1] - origin[1];
        const float z = hint[2] - origin[2];
        const float lengthSq = (y * y + x * x) + z * z;
        if ( 1.0f > lengthSq )
            continue;
        const float gravity = bg_gravity->current.value;
        const float energy = 810000.0f - gravity * z;
        const float discriminant = energy * energy - (gravity * gravity) * lengthSq;
        if ( 0.0f > discriminant )
            continue;
        const float time = sqrtf((energy - sqrtf(discriminant)) * 2.0f) / gravity;
        const float inverse = 1.0f / time;
        velocity[0] = inverse * x;
        velocity[1] = inverse * y;
        velocity[2] = inverse * z + (gravity * time) * 0.5f;
        if ( Actor_Grenade_ValidateThrow_SP(self, origin, hint, velocity) )
            return true;
    }
    return false;
}

static void Actor_Grenade_Approach_SP(const float *landing, const float *target, float *approach)
{
    const float x = landing[0] - target[0];
    const float y = landing[1] - target[1];
    const float length = sqrtf(x * x + y * y);
    const float divisor = -length >= 0.0f ? 1.0f : length;
    const float inverse = 1.0f / divisor;
    approach[0] = (inverse * x) * 29.5f + landing[0];
    approach[1] = (inverse * y) * 29.5f + landing[1];
    approach[2] = landing[2];
}

static bool Actor_Grenade_TryMethods_SP(actor_s *self, const float *origin,
    const float *target, float *start, float *velocity)
{
    const float arm[3] = {0.0f, 0.0f, 40.0f};
    const unsigned int methods[3] = {g_actorSpGrenadeMethod[0],
        g_actorSpGrenadeMethod[1], g_actorSpGrenadeMethod[2]};
    for ( unsigned int method : methods )
    {
        Scr_SetString(&self->GrenadeTossMethod, method, SCRIPTINSTANCE_SERVER);
        if ( Actor_Grenade_CheckThrow_SP(self, origin, arm, target, method,
            start, velocity, 0.0f, true) )
            return true;
    }
    return false;
}

static bool Actor_Grenade_TryAcquire_SP(actor_s *self)
{
    gentity_s *grenade = self->pGrenade.ent();
    if ( !grenade->parent.isDefined() || !grenade->parent.ent()->sentient )
        return false;
    gentity_s *parent = grenade->parent.ent();
    if ( parent->sentient->eTeam != Sentient_EnemyTeam(self->sentient->eTeam)
        || BG_GetWeaponDef(grenade->s.weapon)->weapType == WEAPTYPE_PROJECTILE )
        return false;
    float landing[3];
    Vec3Copy(Actor_SP_GrenadeLandingCache(grenade)->position, landing);
    const float dy = landing[1] - self->ent->r.currentOrigin[1];
    const float dx = landing[0] - self->ent->r.currentOrigin[0];
    if ( sqrtf(dy * dy + dx * dx) > 150.0f )
        return false;
    float target[3], approach[3], start[3], velocity[3];
    Sentient_GetOrigin(parent->sentient, target);
    const bool atLanding = Actor_PointAt(self->ent->r.currentOrigin, landing);
    if ( atLanding )
        Vec3Copy(landing, approach);
    else
        Actor_Grenade_Approach_SP(landing, target, approach);
    if ( !Actor_Grenade_TryMethods_SP(self, landing, target, start, velocity) )
    {
        sentient_s *enemy = Actor_GetTargetSentient(self);
        bool solved = false;
        if ( enemy )
        {
            Sentient_GetOrigin(enemy, target);
            solved = Actor_Grenade_TryMethods_SP(self, landing, target, start, velocity);
            if ( solved && !atLanding )
                Actor_Grenade_Approach_SP(landing, target, approach);
        }
        if ( !solved )
        {
            self->bGrenadeTargetValid = false;
            if ( !Actor_Grenade_FallbackHint_SP(self, landing, velocity) )
                return false;
        }
    }
    Actor_FindPath(self, approach, false, true);
    if ( !Actor_HasPath(self) )
        return false;
    if ( self->goalPosChanged )
        Scr_Notify(self->ent, scr_const.goal_changed, 0);
    if ( !Actor_GetTargetEntity(self) )
    {
        Actor_GetPerfectInfo(self, parent->sentient);
        Sentient_SetEnemy(self->sentient, parent, true);
    }
    self->bGrenadeTossValid = true;
    Vec3Copy(landing, self->vGrenadeTossPos);
    Vec3Copy(velocity, self->vGrenadeTossVel);
    if ( self->bGrenadeTargetValid )
        Vec3Copy(target, self->vGrenadeTargetPos);
    if ( Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner != self->ent )
    {
        grenade->nextthink += 1000;
        Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner = self->ent;
        Actor_SetSubState(self, STATE_GRENADE_ACQUIRE);
    }
    return true;
}

static void Actor_Grenade_Decide_SP(actor_s *self, bool force)
{
    gentity_s *grenade = self->pGrenade.ent();
    const bool own = grenade->parent.isDefined() && grenade->parent.ent() == self->ent;
    Actor_Grenade_Cleanup_SP(self);
    if ( !Actor_GetTargetEntity(self) && grenade->parent.isDefined() )
    {
        gentity_s *parent = grenade->parent.ent();
        sentient_s *sentient = parent->sentient;
        if ( sentient && sentient != self->sentient && sentient->eTeam != self->sentient->eTeam
            && !Actor_CheckIgnore(sentient, self->sentient) )
        {
            Actor_GetPerfectInfo(self, sentient);
            Sentient_SetEnemy(self->sentient, parent, true);
        }
    }
    const float radius = static_cast<float>(BG_GetWeaponDef(grenade->s.weapon)->iExplosionRadius) * 1.1f;
    if ( !force && Actor_HasPath(self)
        && !Actor_Grenade_PathIntersects_SP(&self->Path, self->ent->r.currentOrigin,
            Actor_SP_GrenadeLandingCache(grenade)->position, radius * radius) )
    {
        Actor_SetSubState(self, STATE_GRENADE_FLEE);
        return;
    }
    if ( own )
    {
        Actor_Human_FindPathToGoal_SP(self);
        if ( Actor_HasPath(self) && Actor_GrenadeThreatSafe_SP(self, self->Path.vFinalGoal) )
        {
            Actor_SetSubState(self, STATE_GRENADE_FLEE);
            return;
        }
    }
    else
    {
        pathnode_t *node = Actor_Grenade_FindCover_SP(self, Actor_SP_GrenadeLandingCache(grenade)->position, radius);
        if ( node && Actor_FindPathToNode(self, node, 1) )
        {
            Actor_ClearKeepClaimedNode(self);
            Sentient_ClaimNode(self->sentient, node);
            Actor_SetSubState(self, STATE_GRENADE_TAKECOVER);
            return;
        }
    }
    float normal[2];
    const float distance = Actor_Grenade_AvoidPlane_SP(self, normal);
    Actor_Grenade_FindAway_SP(self, Actor_SP_GrenadeLandingCache(grenade)->position, radius, normal, distance, true, true);
    if ( Actor_HasPath(self) )
    {
        Actor_SetSubState(self, STATE_GRENADE_FLEE);
        return;
    }
    if ( Actor_IsSuppressed_SP(self) )
    {
        Actor_Grenade_FindAway_SP(self, Actor_SP_GrenadeLandingCache(grenade)->position, radius, normal, distance, false, true);
        if ( Actor_HasPath(self) )
        {
            Actor_SetSubState(self, STATE_GRENADE_FLEE);
            return;
        }
    }
    Actor_Grenade_FindEscape_SP(self, Actor_SP_GrenadeLandingCache(grenade)->position, radius, true);
    Actor_SetSubState(self, Actor_HasPath(self) ? STATE_GRENADE_FLEE : STATE_GRENADE_COWER);
}

static void Actor_Grenade_Move_SP(actor_s *self, scr_animscript_t *stop)
{
    if ( self->Path.iPathEndTime && self->Path.iPathEndTime - level.time < 200 )
        Actor_SetAnimScript(self, stop, AI_MOVE_STOP_SOON, AI_ANIM_MOVE_CODE, AI_ANIM_FUNCTION_MOVE);
    else
        Actor_SetAnimScript(self, &g_animScriptTable[self->species]->move, AI_MOVE_RUN,
            AI_ANIM_MOVE_CODE, AI_ANIM_FUNCTION_MOVE);
    self->bUseGoalWeight = false;
}

static void Actor_Grenade_Cower_SP(actor_s *self)
{
    Actor_SetOrientMode(self, AI_ORIENT_DONT_CHANGE);
    Actor_AnimStop(self, &g_animScriptTable[self->species]->grenade_cower);
}

static void Actor_Grenade_Combat_SP(actor_s *self)
{
    if ( !Actor_GetTargetEntity(self) )
    {
        Actor_SetSubState(self, STATE_GRENADE_COWER);
        Actor_Grenade_Cower_SP(self);
        return;
    }
    Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY);
    Actor_Human_ExposedCombatAnim_SP(self);
}

static void Actor_Grenade_Attack_SP(actor_s *self)
{
    if ( !Actor_GetTargetEntity(self) )
    {
        Actor_SetSubState(self, STATE_GRENADE_COWER);
        Actor_Grenade_Cower_SP(self);
        return;
    }
    Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY);
    Actor_AnimSpecific(self, Actor_SP_Ext(self)->grenadeCoverAnim, AI_ANIM_USE_BOTH_DELTAS, true);
}

static void Actor_Grenade_FleeNotice_SP(actor_s *self)
{
    if ( self->pGrenade.isDefined() && !Actor_SP_Ext(self)->grenadeFleeNotice.isDefined() )
    {
        Actor_SP_Ext(self)->grenadeFleeNotice.setEnt(self->pGrenade.ent());
        Scr_AddString(BG_WeaponName(self->pGrenade.ent()->s.weapon),
            SCRIPTINSTANCE_SERVER);
        Scr_Notify(self->ent, scr_const.grenade_flee, 1);
    }
}

static void Actor_Grenade_Flee_SP(actor_s *self)
{
    if ( !Actor_HasPath(self) )
    {
        if ( Actor_GrenadeThreatSafe_SP(self, self->ent->r.currentOrigin) )
        {
            Actor_SetSubState(self, STATE_GRENADE_COMBAT);
            Actor_Grenade_Combat_SP(self);
        }
        else
        {
            Actor_SetSubState(self, STATE_GRENADE_COWER);
            Actor_Grenade_Cower_SP(self);
        }
        return;
    }
    Actor_Grenade_FleeNotice_SP(self);
    Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY_OR_MOTION);
    Actor_TeamMoveBlockedClear(self);
    Actor_MoveAlongPathWithTeam(self, true, false, false);
}

static void Actor_Grenade_Cover_SP(actor_s *self)
{
    if ( !Actor_HasPath(self) )
    {
        pathnode_t *node = self->sentient->pClaimedNode;
        if ( node )
        {
            Actor_Human_NodeAnimUsable_SP(self, node, true, &Actor_SP_Ext(self)->grenadeCoverAnim);
            if ( Actor_SP_Ext(self)->grenadeCoverAnim && Actor_GrenadeThreatSafe_SP(self, self->ent->r.currentOrigin) )
            {
                Actor_SetSubState(self, STATE_GRENADE_COVERATTACK);
                Actor_Grenade_Attack_SP(self);
                return;
            }
        }
        Actor_SetSubState(self, STATE_GRENADE_FLEE);
        Actor_Grenade_Flee_SP(self);
        return;
    }
    Actor_Grenade_FleeNotice_SP(self);
    Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY_OR_MOTION);
    Actor_TeamMoveBlockedClear(self);
    Actor_MoveAlongPathWithTeam(self, true, false, false);
}

static actor_think_result_t Actor_Grenade_ReturnThrow_SP(actor_s *self)
{
    Actor_CheckCollisions(self);
    Actor_SetAnimScript(self, &g_animScriptTable[self->species]->grenade_return_throw,
        AI_MOVE_STOP, AI_ANIM_MOVE_CODE, AI_ANIM_FUNCTION_STOP);
    self->bUseGoalWeight = true;
    if ( Actor_IsAnimScriptAlive(self) )
    {
        Actor_UpdateOriginAndAngles(self);
        return ACTOR_THINK_DONE;
    }
    Actor_SetState(self, AIS_EXPOSED);
    if ( self->pGrenade.isDefined() && Actor_SP_GrenadeLandingCache(self->pGrenade.ent())->throwbackOwner == self->ent
        && (self->pGrenade.ent()->s.lerp.eFlags & 1u) )
        Scr_Error(va("ai classname '%s' at (%g %g %g) finished the grenade return script without throwing a grenade",
            SL_ConvertToString(self->ent->classname, SCRIPTINSTANCE_SERVER), self->ent->r.currentOrigin[0],
            self->ent->r.currentOrigin[1], self->ent->r.currentOrigin[2]), SCRIPTINSTANCE_SERVER);
    return ACTOR_THINK_REPEAT;
}

static bool Actor_Grenade_Reacquire_SP(actor_s *self, bool force)
{
    gentity_s *grenade = self->pGrenade.ent();
    if ( !force )
    {
        const float dy = grenade->r.currentOrigin[1] - self->ent->r.currentOrigin[1];
        const float dx = grenade->r.currentOrigin[0] - self->ent->r.currentOrigin[0];
        if ( 22500.0f >= dy * dy + dx * dx && Actor_Grenade_TryAcquire_SP(self) )
            return false;
    }
    if ( Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner == self->ent
        && Actor_GrenadeThreatSafe_SP(self, self->ent->r.currentOrigin) )
    {
        Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner = NULL;
        self->pGrenade.setEnt(NULL);
        Actor_SetState(self, AIS_EXPOSED);
        return true;
    }
    Actor_Grenade_Decide_SP(self, true);
    return false;
}

static actor_think_result_t Actor_Grenade_Acquire_SP(actor_s *self)
{
    if ( self->pPileUpEnt )
    {
        Actor_Grenade_Decide_SP(self, true);
        actor_s *other = self->pPileUpEnt->actor;
        if ( other && other->pGrenade.isDefined() && other->pGrenade.ent() == self->pGrenade.ent()
            && other->eState[other->stateLevel] == AIS_GRENADE_RESPONSE )
            Actor_Grenade_Reacquire_SP(other, false);
        if ( self->eSubState[self->stateLevel] == STATE_GRENADE_ACQUIRE )
            Actor_SetSubState(self, STATE_GRENADE_COWER);
        return ACTOR_THINK_REPEAT;
    }
    if ( self->Physics.iHitEntnum != ENTITYNUM_NONE )
    {
        Actor_Grenade_Decide_SP(self, true);
        if ( self->eSubState[self->stateLevel] == STATE_GRENADE_ACQUIRE )
            Actor_SetSubState(self, STATE_GRENADE_COWER);
        return ACTOR_THINK_REPEAT;
    }
    if ( Actor_HasPath(self) )
    {
        Actor_SetOrientMode(self, AI_ORIENT_TO_ENEMY_OR_MOTION);
        Actor_Grenade_Move_SP(self, &g_animScriptTable[self->species]->combat);
        Actor_PostThink(self);
        return ACTOR_THINK_DONE;
    }
    const float dy = self->Path.vFinalGoal[1] - self->ent->r.currentOrigin[1];
    const float dx = self->Path.vFinalGoal[0] - self->ent->r.currentOrigin[0];
    if ( !self->bThrowbackGrenades || dy * dy + dx * dx > 100.0f )
        return Actor_Grenade_Reacquire_SP(self, true) ? ACTOR_THINK_REPEAT : ACTOR_THINK_DONE;
    if ( fabsf(self->ent->r.currentOrigin[2] - self->Path.vFinalGoal[2]) > 32.0f
        && Actor_Grenade_Reacquire_SP(self, true) )
        return ACTOR_THINK_REPEAT;
    gentity_s *grenade = self->pGrenade.ent();
    float direction[3];
    for ( int i = 0; i < 3; ++i )
        direction[i] = Actor_SP_GrenadeLandingCache(grenade)->position[i] - self->ent->r.currentOrigin[i];
    if ( direction[0] * direction[0] + direction[1] * direction[1] >= 1.0f )
        Actor_FaceVector(&self->CodeOrient, direction);
    Actor_SetOrientMode(self, AI_ORIENT_DONT_CHANGE);
    self->ScriptOrient.eMode = AI_ORIENT_INVALID;
    if ( Actor_SP_GrenadeLandingCache(grenade)->time <= level.time )
    {
        Actor_SP_GrenadeLandingCache(grenade)->returnThrow = true;
        Actor_SetSubState(self, STATE_GRENADE_THROWBACK);
        return Actor_Grenade_ReturnThrow_SP(self);
    }
    Actor_PostThink(self);
    return ACTOR_THINK_DONE;
}

bool __fastcall Actor_Grenade_Start_SP(actor_s *self, ai_state_t)
{
    if ( !self->pGrenade.isDefined() )
        return false;
    gentity_s *grenade = self->pGrenade.ent();
    if ( Actor_SP_GrenadeLandingCache(grenade)->throwbackOwner || self->bGrenadeTossValid || Actor_SP_GrenadeLandingCache(grenade)->returnThrow
        || !Actor_Grenade_TryAcquire_SP(self) )
        Actor_Grenade_Decide_SP(self, false);
    return true;
}

void __fastcall Actor_Grenade_Finish_SP(actor_s *self, ai_state_t)
{
    Actor_Grenade_Cleanup_SP(self);
}

bool __fastcall Actor_Grenade_Resume_SP(actor_s *self, ai_state_t)
{
    return self->pGrenade.isDefined() && self->bGrenadeTossValid;
}

actor_think_result_t __fastcall Actor_Grenade_Think_SP(actor_s *self)
{
    if ( !self->pGrenade.isDefined() || self->flashBanged )
    {
        Actor_SetState(self, AIS_EXPOSED);
        return ACTOR_THINK_REPEAT;
    }
    Actor_PreThink(self);
    const ai_substate_t substate = self->eSubState[self->stateLevel];
    if ( (substate == STATE_GRENADE_TAKECOVER || substate == STATE_GRENADE_COVERATTACK)
        && !self->sentient->pClaimedNode )
        Actor_Grenade_Decide_SP(self, true);
    switch ( self->eSubState[self->stateLevel] )
    {
    case STATE_GRENADE_FLEE:
        self->pszDebugInfo = "grenade_flee";
        Actor_Grenade_Flee_SP(self);
        break;
    case STATE_GRENADE_TAKECOVER:
        self->pszDebugInfo = "grenade_takecover";
        Actor_Grenade_Cover_SP(self);
        break;
    case STATE_GRENADE_COWER:
        self->pszDebugInfo = "grenade_cower";
        Actor_Grenade_Cower_SP(self);
        break;
    case STATE_GRENADE_COMBAT:
        self->pszDebugInfo = "grenade_combat";
        Actor_Grenade_Combat_SP(self);
        break;
    case STATE_GRENADE_COVERATTACK:
        self->pszDebugInfo = "grenade_coverattack";
        Actor_Grenade_Attack_SP(self);
        break;
    case STATE_GRENADE_ACQUIRE:
        self->pszDebugInfo = "grenade_acquire";
        return Actor_Grenade_Acquire_SP(self);
    case STATE_GRENADE_THROWBACK:
        self->pszDebugInfo = "grenade_throwback";
        return Actor_Grenade_ReturnThrow_SP(self);
    }
    Actor_PostThink(self);
    return ACTOR_THINK_DONE;
}

void __fastcall Actor_Grenade_Pain_SP(actor_s *, gentity_s *, int, const float *, int,
    const float *, hitLocation_t)
{
}

void __fastcall Actor_Grenade_React_SP(actor_s *, gentity_s *, const float *)
{
}
