#pragma once
// See actor_human_sp.cpp.
#include <game/actor.h>
#include <game/actor_events.h>
#include "actor_sp_ext.h"
struct trace_t;
struct pathsort_t;
struct badplace_arc_t;
struct SpawnVar;

int __cdecl G_ActorProneDuration_SP(double seconds);
void __cdecl G_ActorProneAnimGoal_SP(actor_s *actor, DObj *obj, XAnimTree_s *tree, unsigned int animIndex, float weight, float goalTime, float rate, bool complete);
void __cdecl G_EnterActorProne_SP(actor_s *actor, int duration);
void __cdecl G_ExitActorProne_SP(actor_s *actor, int duration);
void __cdecl G_UpdateActorProne_SP(actor_s *actor, bool performTrace);
void __cdecl Actor_Shoot_SP(actor_s *self, float accuracyMod, const float *target, int fireEvent);
char __fastcall Actor_CanShoot_SP(actor_s *self, const float *point, const float *muzzle);
void Actor_Suppress_SP(actor_s *self, sentient_s *suppressor, const float *start, const float *end, const float *closest);
void Actor_UpdateSuppression_SP(actor_s *self);
void Actor_ClearSuppressionFrom_SP(actor_s *self, sentient_s *other);
int Actor_GetSuppressionPlanes_SP(const actor_s *self, float (*normal)[2], float *dist);
bool Actor_HasActiveSuppression_SP(const actor_s *self);
void __fastcall Actor_StateReact_SP(actor_s *, gentity_s *, const float *);
bool Actor_UsingCoverAnim_SP(const actor_s *self);
void __cdecl Actor_React_SP(gentity_s *self, gentity_s *originator, const float *closest);
bool __fastcall Actor_React_Start_SP(actor_s *self, ai_state_t);
void __fastcall Actor_React_Finish_SP(actor_s *self, ai_state_t);
actor_think_result_t __fastcall Actor_React_Think_SP(actor_s *self);
void Actor_ReceiveBadPlaceEvent_SP(actor_s *self, float awareness, ai_badplace_t badplace);
void Actor_BroadcastArcEvent_SP(gentity_s *originator, ai_event_t event, int teamflags, float *origin, float radius, float angle0, float angle1, float halfheight);
void Actor_BroadcastVolumeEvent_SP(gentity_s *originator, ai_event_t event, int teamflags, gentity_s *volume, float radius);
int Path_FindAwayNotCrossPlanes_SP(path_t *path, team_t team, const float *start, const float *danger, float radius, float (*normal)[2], float *dist, int planes, int negotiation);
int Path_FindEscape_SP(path_t *path, team_t team, const float *start, const float *danger, float radius, int negotiation);
bool Actor_EnemyPosRecentlyKnown_SP(actor_s *self, int hadPath);
void G_RegisterHumanCoverDvars_SP();
float Actor_Human_GrenadeCoverScore_SP(actor_s *self, const pathnode_t *node);
bool Actor_Human_CoverUsable_SP(actor_s *self, pathnode_t *node);
pathnode_t *Actor_Human_FindBestCoverNode_SP(actor_s *self);
bool Actor_Human_UseCoverNode_SP(actor_s *self, pathnode_t *node);
int Actor_CheckCoverExitPosWithPath_SP(actor_s *self, const float *exitPos);
void Actor_Human_FindPathToGoal_SP(actor_s *self);
bool Actor_Human_NodeAnim_SP(actor_s *self, const pathnode_t *node, scr_animscript_t **anim);
void Actor_Human_NodeAngles_SP(const pathnode_t *node, float *angles);
bool Actor_Human_NodeFacingPoint_SP(const float *point, const pathnode_t *node, const float *angles);
bool Actor_Human_NodeAnimUsable_SP( actor_s *self, const pathnode_t *node, bool regardlessVisible, scr_animscript_t **anim);
bool Actor_Human_AtClaimedNode_SP(actor_s *self);
void Actor_Human_ExposedCombatAnim_SP(actor_s *self);
actor_think_result_t __fastcall Actor_Human_Exposed_Think_SP(actor_s *self);
void Actor_UpdateEnemyGoal_SP(actor_s *self);
actor_think_result_t Actor_TurretPositionAndBlend_SP(actor_s *self);
bool Actor_GrenadeThreatSafe_SP(actor_s *self, const float *point);
bool __fastcall Actor_Turret_Start_SP(actor_s *self, ai_state_t previous);
void __fastcall Actor_Turret_Finish_SP(actor_s *self, ai_state_t next);
void __fastcall Actor_Turret_Suspend_SP(actor_s *self, ai_state_t);
void __fastcall Actor_Turret_Pain_SP(actor_s *self, gentity_s *attacker, int, const float *, int, const float *, hitLocation_t);
actor_think_result_t __fastcall Actor_Turret_Think_SP(actor_s *self);

bool Actor_Grenade_GetMagicVelocity_SP(actor_s *self, const float *origin,
    const float *target, float *velocity);
void Actor_Grenade_Predict_SP(gentity_s *grenade);
void Actor_Grenade_Pickup_SP(actor_s *self);
void Actor_Grenade_Cleanup_SP(actor_s *self);
void Actor_Grenade_Throw_SP(actor_s *self);
bool Actor_Grenade_CheckThrow_SP(actor_s *self, const float *origin,
    const float *armOffset, const float *target, unsigned method,
    float *start, float *velocity, float randomRange, bool allowHeld);
bool Actor_Grenade_CheckThrowEnemy_SP(actor_s *self, const float *origin,
    const float *armOffset, unsigned method, float *start, float *velocity,
    float randomRange, bool allowHeld);
extern const dvar_t *ai_debugGrenadeHintArc;
void Actor_Grenade_Ping_SP(actor_s *self, gentity_s *grenade);
bool __fastcall Actor_Grenade_Start_SP(actor_s *self, ai_state_t previous);
void __fastcall Actor_Grenade_Finish_SP(actor_s *self, ai_state_t next);
bool __fastcall Actor_Grenade_Resume_SP(actor_s *self, ai_state_t previous);
actor_think_result_t __fastcall Actor_Grenade_Think_SP(actor_s *self);
void __fastcall Actor_Grenade_Pain_SP(actor_s *self, gentity_s *attacker, int damage,
    const float *point, int mod, const float *direction, hitLocation_t hit);
void __fastcall Actor_Grenade_React_SP(actor_s *self, gentity_s *other, const float *point);

void Actor_Human_RegisterDvars();
bool __fastcall Actor_CoverArrival_Start_SP(actor_s *self, ai_state_t previous);
void __fastcall Actor_CoverArrival_Finish_SP(actor_s *self, ai_state_t next);
bool __fastcall Actor_CoverArrival_Resume_SP(actor_s *self, ai_state_t previous);
actor_think_result_t __fastcall Actor_CoverArrival_Think_SP(actor_s *self);
