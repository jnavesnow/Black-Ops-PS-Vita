// mod (vita): the campaign's checkpoints. The base writes the whole state of the game (g_sp_save_*.inl) and could so far only
// read it for a comparison; here it goes back into the running mission. Included at the end of g_sp_savegame.cpp.
// Order: the game begins anew without its scripts (G_InitGame, loadGame), then G_LoadGame's own order (SP 0x007ECB50), then
// what has no place in the original's records: segments 5 (needed before the entities) and 6 (needed after them).
#ifdef __vita__
#include <game/g_targets.h>
#include <glass/glass_server.h>
#include <physics/destructible.h>
#include <vehicle/nitrous_vehicle.h>
#include <server_mp/sv_main_mp.h>
#include <server_mp/sv_init_mp.h>
#include <qcommon/dobj_management.h>
#include <server/sv_world.h>
#include <game_mp/g_spawn_mp.h>
extern int g_me; // vita/join.h
#include <game_mp/g_utils_mp.h>
#include <game/g_vehicle_path.h>
extern XAnimInfo g_xAnimInfo[]; extern HunkUser *g_pieceArrayHunk; extern unsigned int s_numDestructibles; extern XModel *cached_models[512];
extern TIMED_RADIUS_DAMAGE g_timed_radius_damage[]; extern int g_timed_radius_damage_count; void G_SideTargets(SideIO io);
bool g_spRestoring; static MemoryFile *s_side; static bool s_sideSaving; static int s_loadedAt; static bool s_wanted;

static void Side_Data(void *data, int size)
{
    for (int at = 0; at < size; at += 4096)
    {
        const int n = size - at < 4096 ? size - at : 4096; unsigned char *p = (unsigned char *)data + at;
        if (s_sideSaving) MemFile_WriteData(s_side, n, p); else MemFile_ReadData(s_side, n, p);
    }
}
static int Side_Int(int value) { Side_Data(&value, 4); return value; }
static void Side_String(unsigned short *name) // a name of the server's scripts; 0 stays 0
{
    if (s_sideSaving) { if (Side_Int(*name != 0)) MemFile_WriteCString(s_side, (char *)SL_ConvertToString(*name, SCRIPTINSTANCE_SERVER)); }
    else *name = Side_Int(0) ? SL_GetString(MemFile_ReadCString(s_side), 0, SCRIPTINSTANCE_SERVER) : 0;
}
static void Side_IO(void *data, int size, int kind)
{
    if (kind == SIDE_RAW) { Side_Data(data, size); return; }
    unsigned short *names = (unsigned short *)data; const int count = size / 2;
    if (s_sideSaving) { for (int i = 0; i < count; ++i) if (names[i]) Side_Int(i), Side_String(&names[i]); Side_Int(-1); return; }
    for (int i; (i = Side_Int(0)) >= 0;) { if (i >= count) Com_Error(ERR_DROP, "checkpoint: name %i of %i", i, count); Side_String(&names[i]); }
}
static void Side_Release(void *data, int size, int kind) { if (kind == SIDE_STRINGS) for (int i = 0; i < size / 2; ++i) Scr_SetString((unsigned short *)data + i, 0, SCRIPTINSTANCE_SERVER); }

// ---- segment 5: before the entities ----
// The server's texts: models, sounds, effects, goals. The first four belong to this run. The tables that only ever grow keep what has come since.
static bool Side_Grows(int i) { static const int T[][2] = { { 515, 1023 }, { 1568, 512 }, { 2080, 196 }, { 2532, 16 }, { 3115, 32 }, { 3180, 65 } }; for (const auto &t : T) if (i >= t[0] && i < t[0] + t[1]) return true; return false; }
static void Side_Texts()
{
    const int count = ARRAY_COUNT(sv.configstrings);
    if (s_sideSaving)
    {
        for (int i = 4; i < count; ++i) { const char *t = SV_GetConfigstringConst(i) ? SL_ConvertToString(SV_GetConfigstringConst(i), SCRIPTINSTANCE_SERVER) : nullptr; if (t && *t) { Side_Int(i); MemFile_WriteCString(s_side, (char *)t); } }
        Side_Int(-1); return;
    }
    int next = 4, changed = 0;
    for (;;)
    {
        const int i = Side_Int(0), upTo = i < 0 ? count : i; if (i >= count) Com_Error(ERR_DROP, "checkpoint: text %i", i);
        for (; next < upTo; ++next) if (!Side_Grows(next) && SV_GetConfigstringConst(next) && *SL_ConvertToString(SV_GetConfigstringConst(next), SCRIPTINSTANCE_SERVER)) SV_SetConfigstring(next, (char *)""), ++changed;
        if (i < 0) break;
        char *t = MemFile_ReadCString(s_side); const unsigned now = SV_GetConfigstringConst(i); next = i + 1;
        if (now && !strcmp(SL_ConvertToString(now, SCRIPTINSTANCE_SERVER), t)) continue;
        SV_SetConfigstring(i, t); ++changed; if (i > 1568 && i < 1568 + 512) cached_models[i - 1568] = SV_XModelGet(t);
    }
    printf("VITA checkpoint: %d of the server's texts put back\n", changed);
}
static void Side_Before() { Side_Texts(); Path_SP_SideLinks(s_side, s_sideSaving); }

// ---- segment 6: after the entities ----
static void Side_Level()
{
    Side_Data(level.objectives, sizeof level.objectives); Side_Data(level.objectivesClientMask, sizeof level.objectivesClientMask); Side_Data(&level.previousTime, 4); Side_Data(&level.frametime, 4); Side_Data(&level.startTime, 4);
    Side_Data(&level.bPlayerIgnoreRadiusDamage, 4); Side_Data(level.modelMap, sizeof level.modelMap); Side_Data(&level.numConnectedClients, 4); Side_Data(level.sortedClients, sizeof level.sortedClients);
    Side_Data(&g_timed_radius_damage_count, 4); Side_Data(g_timed_radius_damage, sizeof(TIMED_RADIUS_DAMAGE) * 32); Side_Data(gCustomPaths, sizeof gCustomPaths);
    G_SideTargets(Side_IO); G_SP_SideEntities(Side_IO); G_SP_SidePlayers(Side_IO); G_SP_SideCampaign(Side_IO); G_SP_SideActors(Side_IO);
}
static void Side_Glass() // broken panes stay broken, whole ones are whole again
{
    int count = Side_Int(svGlasses.numGlasses); if (count != (int)svGlasses.numGlasses) Com_Error(ERR_DROP, "checkpoint: %i panes", count);
    for (int i = 0; i < count; ++i)
    {
        GlassServer &g = svGlasses.glasses[i]; int s[2] = { *(int *)&g.state, g.stateChangeTime }; const int was = s[0]; Side_Data(s, 8); Side_Data(&g.health, sizeof(GlassServer) - offsetof(GlassServer, health));
        if (!s_sideSaving) { *(int *)&g.state = s[0]; g.stateChangeTime = was == s[0] ? s[1] : level.time; }
    }
}
static void Side_ActorsMore() // what the base's record of a soldier leaves out: g_sp_save_actor.inl ends before it
{
    for (int i = 0; i < MAX_ACTORS; ++i)
    {
        if (!level.actors[i].inuse) continue;
        actor_sp_ext_t *x = Actor_SP_Ext(&level.actors[i]);
        x->followMin = Side_Int(x->followMin); x->followMax = Side_Int(x->followMax); x->chainFallback = (short)Side_Int(x->chainFallback); x->turretAnimIndex = (unsigned short)Side_Int(x->turretAnimIndex); x->hasTurretAnim = Side_Int(x->hasTurretAnim) != 0;
        x->iReactTime = Side_Int(x->iReactTime); Side_Data(x->reactOrigin, 12);
        const int node = Side_Int(s_sideSaving ? Path_SaveNode(x->chainNode) : 0), script = Side_Int(s_sideSaving ? SP_SaveAnimScript(x->grenadeCoverAnim, (const unsigned char *)&level.actors[i]) : 0), notice = Side_Int(s_sideSaving ? x->grenadeFleeNotice.number : 0);
        if (s_sideSaving) continue;
        x->chainNode = Path_LoadNode(node); x->grenadeCoverAnim = SP_LoadAnimScript(script, (unsigned char *)&level.actors[i]); x->grenadeFleeNotice = {}; if (notice) x->grenadeFleeNotice.setEnt(&g_entities[notice - 1]);
        memset(x->sightTraceHitNum, 0, sizeof x->sightTraceHitNum);
    }
}
static void Side_Destructibles()
{
    if (s_sideSaving)
    {
        for (int i = 0; i < VITA_DESTRUCTIBLES; ++i)
        {
            Destructible d = s_destructibles[i]; if (d.entNum == ENTITYNUM_NONE || !d.ddef) continue;
            Side_Int(i); MemFile_WriteCString(s_side, (char *)d.ddef->name); const int pieces = Side_Int(d.pieceArray ? d.ddef->numPieces : 0); const DESTRUCTIBLE_PIECE_INFO *piece = d.pieceArray; d.pieceArray = nullptr; d.ddef = nullptr; Side_Data(&d, sizeof d);
            for (int k = 0; k < pieces; ++k) { DESTRUCTIBLE_PIECE_INFO one = piece[k]; one.xdollHandle = 0; one.fx = 0; one.burnData.fx = 0; one.burnData.sndId = 0; Side_Data(&one, sizeof one); }
        }
        Side_Int(-1); return;
    }
    for (int i; (i = Side_Int(0)) >= 0;)
    {
        if (i >= VITA_DESTRUCTIBLES) Com_Error(ERR_DROP, "checkpoint: breakable thing %i", i); Destructible &d = s_destructibles[i]; DestructibleDef *def = DestructibleDefPrecache(MemFile_ReadCString(s_side)); const int pieces = Side_Int(0); Side_Data(&d, sizeof d);
        if (!def || (pieces && pieces != def->numPieces)) Com_Error(ERR_DROP, "checkpoint: another breakable thing"); d.ddef = def; d.destructiblePoseID = 0; d.pieceArray = nullptr; ++s_numDestructibles; if (!pieces) continue;
        d.pieceArray = (DESTRUCTIBLE_PIECE_INFO *)Hunk_UserAlloc(g_pieceArrayHunk, sizeof(DESTRUCTIBLE_PIECE_INFO) * pieces, 4, nullptr); if (!d.pieceArray) Com_Error(ERR_DROP, "checkpoint: no room for breakable things"); Side_Data(d.pieceArray, 0); for (int k = 0; k < pieces; ++k) Side_Data(&d.pieceArray[k], sizeof(DESTRUCTIBLE_PIECE_INFO));
    }
}

// The animations of an entity: a tree of nodes, the parent before its children.
static unsigned short s_treeAt[XANIM_INFO_MAX]; static int s_treeNodes;
struct SideNode { short parent, notifyIndex; unsigned short anim, notifyChild, notifyType; XAnimState state; };
static void Side_WriteNodes(unsigned index, int parent)
{
    for (; index; index = g_xAnimInfo[index].next)
    {
        const XAnimInfo &x = g_xAnimInfo[index]; SideNode n = { (short)parent, x.notifyIndex, x.animIndex, x.notifyChild, x.notifyType, x.state }; const int me = s_treeNodes++;
        Side_Int(me); Side_Data(&n, sizeof n); unsigned short name = x.notifyName; Side_String(&name); Side_WriteNodes(x.children, me);
    }
}
static void Side_ReadNodes(DObj *obj, XAnimTree_s *tree)
{
    static XModelNameMap map[512]; if (obj) XAnimInitModelMap(obj->localModels, obj->numModels, map); if (tree) XAnimClearTree(tree); s_treeNodes = 0;
    for (int me; (me = Side_Int(0)) >= 0;)
    {
        SideNode n; unsigned short name = 0; Side_Data(&n, sizeof n); Side_String(&name); if (me != s_treeNodes || me >= XANIM_INFO_MAX || n.parent >= me) Com_Error(ERR_DROP, "checkpoint: animation node %i", me); ++s_treeNodes; s_treeAt[me] = 0;
        if (!obj || !tree || !tree->anims || n.anim >= tree->anims->size || (n.parent >= 0 && !s_treeAt[n.parent])) { Scr_SetString(&name, 0, SCRIPTINSTANCE_SERVER); continue; }
        const XAnimEntry *entry = &tree->anims->entries[n.anim]; const unsigned made = XAnimAllocInfoWithParent(tree, IsLeafNode(entry) ? (unsigned short)XAnimGetAnimMap(entry->parts, map) : 0, n.anim, n.parent < 0 ? 0 : s_treeAt[n.parent], 1);
        XAnimInfo &x = g_xAnimInfo[made]; XAnimInitInfo(&x); x.state = n.state; x.notifyIndex = n.notifyIndex; x.notifyChild = n.notifyChild; x.notifyType = n.notifyType; x.notifyName = name; s_treeAt[me] = (unsigned short)made;
    }
}
static void Side_Trees()
{
    int trees = 0, nodes = 0;
    for (int i = 0; i < MAX_GENTITIES; ++i)
    {
        gentity_s *ent = &g_entities[i]; if (!ent->r.inuse || ent->client) continue; DObj *obj = Com_GetServerDObj(i); XAnimTree_s *tree = obj ? obj->localTree : nullptr;
        if (s_sideSaving) { if (!tree || !tree->children) continue; Side_Int(i); s_treeNodes = 0; Side_WriteNodes(tree->children, -1); Side_Int(-1); }
    }
    if (s_sideSaving) { Side_Int(-1); return; }
    for (int i; (i = Side_Int(0)) >= 0;) { if (i >= MAX_GENTITIES) Com_Error(ERR_DROP, "checkpoint: animated entity %i", i); DObj *obj = Com_GetServerDObj(i); Side_ReadNodes(obj, obj ? obj->localTree : nullptr); ++trees; nodes += s_treeNodes; }
    printf("VITA checkpoint: %d animated, %d nodes\n", trees, nodes);
}

// Vehicles with a body of their own: their speed, their controls, the path they follow.
struct SideVehicle { bool there, active, path; int flags, notify, serverNotify, stateFlags, boostStart, throttleHeld; float v[24], velocity[3], turn[3]; };
#define VEHICLE_FLOATS { &n->m_throttle, &n->m_brake, &n->m_hand_brake, &n->m_script_brake, &n->m_steer_factor, &n->m_forward_vel, &n->m_hand_brake_friction_time, &n->m_fake_rpm, &n->m_speed_scale, &n->m_drivepath_scale, &n->m_boost_time_pool, &n->m_desired_speed_factor, &n->m_acceleration_factor, &n->m_power_braking_factor, &n->m_braking_factor, &n->m_coasting_factor, &n->m_steer_current_angle, &n->m_steer_max_angle, &n->m_steer_speed, &n->m_current_front_side_fric_scale, &n->m_current_rear_side_fric_scale, &n->m_current_front_fwd_fric_scale, &n->m_current_rear_fwd_fric_scale, &n->m_stuck_time }
static void Side_Vehicles()
{
    for (int i = 0; i < MAX_VEHICLES; ++i)
    {
        scr_vehicle_s *veh = &level.vehicles[i]; if (veh->entNum == ENTITYNUM_NONE) continue; NitrousVehicle *n = veh->nitrousVehicle; SideVehicle s; memset(&s, 0, sizeof s);
        if (s_sideSaving)
        {
            if (n) { s.there = true; s.active = n->m_phys_user_data != nullptr; s.path = n->m_vpc != nullptr; s.flags = n->m_flags; s.notify = n->m_notify_flags; s.serverNotify = n->m_server_notify_flags; s.stateFlags = n->m_state_flags; s.boostStart = n->m_boost_start_time; s.throttleHeld = n->m_throttle_held_down; float *at[] = VEHICLE_FLOATS; for (int k = 0; k < 24; ++k) s.v[k] = *at[k]; if (s.active) { phys_vec3 a, b; n->get_velocity(&a); n->get_a_velocity(&b); s.velocity[0] = a.x; s.velocity[1] = a.y; s.velocity[2] = a.z; s.turn[0] = b.x; s.turn[1] = b.y; s.turn[2] = b.z; } }
            Side_Data(&s, sizeof s); continue;
        }
        Side_Data(&s, sizeof s); if (!s.there) continue; gentity_s *ent = &g_entities[veh->entNum]; const vehicle_info_t *info = BG_GetVehicleInfo(veh->infoIdx); if (!info->isNitrous) continue;
        Sys_EnterCriticalSection(CRITSECT_PHYSICS_UPDATE); Sys_EnterCriticalSection(CRITSECT_PHYSICS); veh->nitrousVehicle = n = (NitrousVehicle *)NitrousVehicle::add_vehicle(ent->s.number);
        if (n)
        {
            n->init(ent, &info->nitrousVehParams); if (s.active && !n->m_phys_user_data) n->unpause_physics(); float *at[] = VEHICLE_FLOATS; for (int k = 0; k < 24; ++k) *at[k] = s.v[k]; n->m_notify_flags = s.notify; n->m_server_notify_flags = s.serverNotify; n->m_state_flags = s.stateFlags; n->m_boost_start_time = s.boostStart; n->m_throttle_held_down = s.throttleHeld;
            if (n->m_phys_user_data) { const int id = (int)n->m_phys_user_data; Phys_ObjSetVelocity(id, s.velocity); Phys_ObjSetAngularVelocityRaw(id, s.turn); } if (s.path) n->start_path(s.flags & 0x100 ? 1 : 0); n->m_flags = s.flags;
        }
        Sys_LeaveCriticalSection(CRITSECT_PHYSICS); Sys_LeaveCriticalSection(CRITSECT_PHYSICS_UPDATE);
    }
}
void vita_client_journal(SideIO io, bool saving); // vita/cgame.cpp: what the server has told the player's side (music, ambience, lights)
static void Side_Segment(SPSaveGame *save, int index, bool saving) { s_side = &save->memFile[0]; s_sideSaving = saving; if (saving) SP_SaveMemory_StartSegment(save, index, true); else SP_SaveMemory_MoveToSegment(save, index, true); }
static void G_SP_SaveSide(SPSaveGame *save)
{
    Side_Segment(save, 5, true); Side_Before(); Side_Segment(save, 6, true); Side_Level(); Side_Glass(); Side_ActorsMore(); Side_Destructibles(); Side_Trees(); Side_Vehicles(); vita_client_journal(Side_IO, true); Side_Int(0x6B636863);
}

// ---- the restore ----
static void Load_Handles(void *record, const SPEntitySaveField *fields, unsigned count) { for (unsigned i = 0; i < count; ++i) if (fields[i].type == 3 || fields[i].type == 7) *(int *)((unsigned char *)record + fields[i].offset) = 0; }
static void G_LoadLevelSystems(MemoryFile *memFile)
{
    G_LoadCurves(memFile, cCurveManager::mCurves);
    G_SP_ReadAnimCommandRecords(memFile); G_SP_ReadAnimCommandList(memFile); G_SP_ReadAnimCommandHeads(memFile); G_SP_ResetAnimCommands(); // the history only feeds snapshots
    static unsigned int sounds[32][19]; G_LoadVehicleInfoSounds(memFile, sounds); for (int i = 0; i < bg_numVehicleInfos; ++i) for (int j = 0; j < 19; ++j) bg_vehicleInfos[i].sndIndices[j] = sounds[i][j];
    for (int i = 0; i < ARRAY_COUNT(turretInfoStore); ++i) { memset(&level.turrets[i], 0, sizeof(TurretInfo)); G_ReadTurret(&level.turrets[i], memFile); }
    for (int i = 0; i < ARRAY_COUNT(g_scr_data.actorCorpseInfo); ++i) G_ReadActorCorpse(&g_scr_data.actorCorpseInfo[i], memFile);
    G_ReadThreatBias(&g_threatBias, memFile); g_listenerCount = G_ReadEventListeners(memFile, g_AIEVlisteners); level.pendingTriggerListSize = G_ReadPendingTriggers(memFile, level.pendingTriggerList); level.currentTriggerListSize = 0;
    int cues[32]; G_ReadWeaponCues(memFile, cues); for (int i = 0; i < 32; ++i) { level.droppedWeaponCue[i] = {}; if (cues[i]) level.droppedWeaponCue[i].setEnt(&g_entities[cues[i] - 1]); }
    G_ReadAttractors(memFile, attrGlob.attractors); int zero; MemFile_ReadData(memFile, 4, (unsigned char *)&zero);
}
static int s_stage; static void Stage(const char *what) { void vita_guard(const char *); vita_guard(what); ++s_stage; printf("VITA checkpoint: %s\n", what); fflush(stdout); }
bool G_SP_Restore(SPSaveGame *save)
{
    MemoryFile *memFile = &save->memFile[0]; const unsigned began = Sys_Milliseconds(); g_spRestoring = true; s_stage = 0;
    // the map's own entities, just spawned, and the scripts' machine (SP 0x007ECB6C..)
    const dvar_s *movingPaths = Dvar_FindVar("enable_moving_paths"); if (movingPaths) Dvar_SetInt((dvar_s *)movingPaths, 0); G_FreeEntities(true); if (movingPaths) Dvar_SetInt((dvar_s *)movingPaths, 1);
    HudElem_DestroyAll(); Path_ShutdownBadPlaces(); for (unsigned int i = 0; i < g_path.actualNodeCount; ++i) Scr_FreeEntityNum(i, 2, SCRIPTINSTANCE_SERVER); for (int i = 0; i < s_numNodes; ++i) Scr_FreeEntityNum(s_nodes[i].index, 3, SCRIPTINSTANCE_SERVER);
    Actor_FreeThreatBiasGroups(); G_SP_SideCampaign(Side_Release); Scr_ShutdownSystem(SCRIPTINSTANCE_SERVER, 1, 1); G_SP_ResetAnimCommands(); level.initializing = 1; Stage("the old state is gone");
    SP_SaveMemory_MoveToSegment(save, 2, true); G_LoadGame_Globals(memFile); Sentient_ReadGlobals(memFile); Stage("numbers and settings");
    SP_SaveMemory_MoveToSegment(save, 4, true); for (unsigned int i = 0; i < CLASS_NUM_COUNT; ++i) Scr_RemoveClassMap(SCRIPTINSTANCE_SERVER, i); Scr_Load(SCRIPTINSTANCE_SERVER, memFile); Stage("scripts");
    Side_Segment(save, 5, false); Side_Before(); Stage("texts and links");
    SP_SaveMemory_MoveToSegment(save, 3, true); G_LoadPathNodes(memFile);
    int number, index, entities = 0; MemFile_ReadData(memFile, 4, (unsigned char *)&number); if (number < 0 || number > MAX_GENTITIES) Com_Error(ERR_DROP, "checkpoint: %i entities", number);
    int uses[MAX_GENTITIES]; for (int i = 0; i < MAX_GENTITIES; ++i) uses[i] = g_entities[i].s.lerp.useCount; memset(g_entities, 0, sizeof(gentity_s) * MAX_GENTITIES); memset(g_entSpExt, 0, sizeof(gentitySpExt) * MAX_GENTITIES); for (int i = 0; i < MAX_GENTITIES; ++i) { g_entities[i].s.lerp.useCount = uses[i]; G_SP_ClearScriptedAnim(&g_entities[i]); }
    for (;;)
    {
        MemFile_ReadData(memFile, 4, (unsigned char *)&index); if (index < 0) break; if (index >= MAX_GENTITIES) Com_Error(ERR_DROP, "checkpoint: entity %i", index);
        scripted_anim_sp_t scripted; int sequence; if (G_ReadEntity(&g_entities[index], &g_entSpExt[index], &scripted, &sequence, memFile)) *G_SP_AllocScriptedAnim(&g_entities[index]) = scripted; ++entities;
    }
    level.num_entities = number; level.firstFreeEnt = level.lastFreeEnt = nullptr;
    for (int i = Com_GetFirstFreeEntityNum(); i < number; ++i) { gentity_s *e = &g_entities[i]; if (e->r.inuse) continue; e->nextFree = nullptr; if (level.lastFreeEnt) level.lastFreeEnt->nextFree = e; else level.firstFreeEnt = e; level.lastFreeEnt = e; }
    g_entities[ENTITYNUM_NONE].flags |= 0x4000000u; Stage("entities"); G_ReadBadPlaces(memFile);
    for (;;)
    {
        MemFile_ReadData(memFile, 4, (unsigned char *)&index); if (index < 0) break; if (index >= level.maxclients) Com_Error(ERR_DROP, "checkpoint: player %i", index); gclient_s *client = &level.clients[index]; SPClientSaveExt ext; G_ReadClient(client, &ext, memFile, nullptr);
        g_clientSpExt[index] = ext.ext; g_clientSpExt[index].lookatent = {}; if (ext.ext.lookatent.number) g_clientSpExt[index].lookatent.setEnt(&g_entities[ext.ext.lookatent.number - 1]); // registered anew where it now lies
        SP_ReleaseEntityFields(s_clientExtFields, ARRAY_COUNT(s_clientExtFields), &ext); G_SP_PlayerX1State(index) = ext.x1; G_SP_PlayerBuiltinState(index) = ext.builtin;
    }
    for (int i = 0; i < MAX_ACTORS; ++i) { actor_s *a = &level.actors[i]; memset((void *)Actor_SP_Ext(a), 0, sizeof(actor_sp_ext_t)); G_ReadActor(a, Actor_SP_Ext(a), memFile); } for (int i = 0; i < MAX_SENTIENTS; ++i) G_ReadSentient(&level.sentients[i], memFile); Stage("people");
    for (int i = 0; i < SP_VEHICLE_COUNT; ++i) { level.vehicles[i].entNum = ENTITYNUM_NONE; G_ReadVehicle(&level.vehicles[i], memFile); } G_LoadLevelSystems(memFile); Stage("vehicles and systems");
    Side_Segment(save, 6, false); Side_Level(); Side_Glass(); Side_ActorsMore(); Side_Destructibles(); SV_LocateGameData(level.gentities, level.num_entities, sizeof(gentity_s), &level.clients->ps, sizeof(gclient_s));
    for (int i = 0; i < MAX_GENTITIES; ++i) { gentity_s *e = &g_entities[i]; if (e->r.inuse && !e->client) G_DObjUpdate(e); } Side_Trees(); // models first, then what they are doing
    for (int i = 0; i < MAX_GENTITIES; ++i) { gentity_s *e = &g_entities[i]; if (!e->r.inuse || !e->r.linked) continue; e->r.linked = 0; SV_LinkEntity(e); } Stage("models and animations");
    Side_Vehicles(); vita_client_journal(Side_IO, false); if (Side_Int(0) != 0x6B636863) Com_Error(ERR_DROP, "checkpoint: its end is missing"); Scr_LoadPost(SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < level.maxclients; ++i)
    {
        client_t *c = &svs.clients[i]; gentity_s *e = &g_entities[i]; c->gentity = e; if (!e->r.inuse || !e->client) continue; c->scriptId = e->client->sess.scriptPersId; c->lastUsercmd.serverTime = 0; level_bgs.clientinfo[i].infoValid = level_bgs.clientinfo[i].nextValid = 1; level_bgs.clientinfo[i].clientNum = i; level_bgs.clientinfo[i].team = e->client->sess.cs.team; level_bgs.clientinfo[i].dobjDirty = 1;
        e->client->ps.eFlags |= 2; SetClientViewAngle(e, e->client->ps.viewangles);
    }
    level.initializing = 0; g_spRestoring = false; s_loadedAt = level.time; save->state = SP_SAVE_STATE_COMMITTED; extern scr_data_sp_t g_scr_data_sp; if (g_scr_data_sp.saveRestored) Scr_FreeThread(Scr_ExecEntThread(&g_entities[ENTITYNUM_WORLD], g_scr_data_sp.saveRestored, 0), SCRIPTINSTANCE_SERVER);
    { void vita_path_say(const char *); vita_path_say("restored"); } printf("VITA checkpoint: back at %d ms, %d entities, %u ms\n", level.time, entities, Sys_Milliseconds() - began); fflush(stdout); return true;
}

// ---- asking for it ----
bool G_SP_CheckpointThere() { const SPSaveGame *s = SP_GetSaveBuffer(1); return s && s->state == SP_SAVE_STATE_COMMITTED && s->header.bodySize && !I_stricmp(s->header.mapName, Dvar_GetString("mapname")); }
bool G_SP_RecentlyLoaded() { return s_loadedAt && level.time - s_loadedAt < 5000 && level.time >= s_loadedAt; }
bool G_SP_RestoreWanted() { return s_wanted; }
void G_SP_WantRestore() // a frame later, where the engine restarts a level (SV_MapRestart)
{
    if (s_wanted) return; s_wanted = true; Com_SetTimeScale(1.0f); Dvar_SetIntByName("cl_paused", 0); g_spLevelExit.loadGameTime = 0; g_spLevelExit.loadGameContinue = 0; SP_ClearLoadGame();
    void SP_WantFastRestart(); SP_WantFastRestart(); printf("VITA checkpoint: asked for at %d ms\n", level.time);
}
void G_SP_RestoreNow() // in place of SV_RestartGameProgs and SV_ReconnectClients: whoever plays stays connected
{
    s_wanted = false; const int before = level.time; SPSaveGame *save = nullptr; const dvar_s *skill = Dvar_FindVar("g_gameskill"); const int was = skill ? skill->current.integer : 0; Dvar_ResetDvars(0x1000u, DVAR_SOURCE_INTERNAL); if (skill) Dvar_SetInt((dvar_s *)skill, was);
    SV_RestartGameProgs(0, true, &save); if (!save) Com_Error(ERR_DROP, "checkpoint: it could not be read"); G_SP_ClearSaveGameQueue(); bgs = &level_bgs; G_SP_Restore(save); bgs = nullptr; extern int g_vitaClockLost; g_vitaClockLost += before - level.time; // the display's own clock never goes back
    for (int i = 0; i < com_maxclients->current.integer; ++i) if (svs.clients[i].header.state >= CS_CONNECTED) svs.clients[i].connectState = 10; // CA_ACTIVE
}

// ---- made final, and on the memory card ----
struct CardHead { char magic[8]; unsigned stamp; int bytes; SPMemorySaveHeader header; };
bool vita_save(const char *path, const void *data, int size); extern "C" const unsigned g_vitaBuild; // vita/stats.cpp; tools/b.sh: another program would read it wrongly
static const char *CardPath(const char *map) { static char p[96]; snprintf(p, sizeof p, "ux0:data/blackops/save/%s", map); return p; }
static void ToCard(const SPSaveGame *save)
{
    static unsigned char *whole; static int room; const int n = sizeof(CardHead) + save->header.bodySize; if (room < n) { free(whole); whole = (unsigned char *)malloc(room = n + 65536); if (!whole) { room = 0; return; } }
    CardHead h; memcpy(h.magic, "BO1SAVE", 8); h.stamp = g_vitaBuild; h.bytes = save->header.bodySize; h.header = save->header; memcpy(whole, &h, sizeof h); memcpy(whole + sizeof h, save->memFile[0].buffer, save->header.bodySize); if (!vita_save(CardPath(save->header.mapName), whole, n)) printf("VITA checkpoint: not on the card\n");
}
static bool s_goodSave = true; /* SP 0x004F5140: "yes" as long as no save has overflowed */ bool G_SP_CheckpointGood() { return s_goodSave; }
static void G_SP_Saved(SPSaveGame *save, bool final) // the state is written into memory; "levelstart" and autosave_game_now's are final at once
{
    { void vita_path_say(const char *); vita_path_say("saved"); } s_goodSave = true; printf("VITA checkpoint: %s, %d KB, at %d ms, %u ms%s\n", save->header.filename, save->header.bodySize >> 10, level.time, Sys_Milliseconds() - (unsigned)s_lastSaveRequestTime, final ? "" : ", not final yet"); if (final) { SP_SaveMemory_Commit(save); ToCard(SP_GetSaveBuffer(1)); }
}
int G_SP_CommitCheckpoint(int id) // commitSave: only the one that is meant
{
    SPSaveGame *save = SP_GetSaveBuffer(0); if (save->state != SP_SAVE_STATE_VALID || save->header.saveId != id || g_entities[g_me].health <= 0) return 0; SP_SaveMemory_Commit(save); ToCard(SP_GetSaveBuffer(1)); return 1;
}
// RESUME: the card's checkpoint into memory; the mission has begun and gives way to it.
bool vita_saved_some(const char *path, void *to, int most, int *size);
bool G_SP_CheckpointFromCard(const char *map)
{
    SPSaveGame *save = SP_GetSaveBuffer(1); if (!save || save->memFile[0].bufferSize < 0x1000) return false; unsigned char *whole = (unsigned char *)malloc(sizeof(CardHead) + SAVE_ROOM); if (!whole) return false; int n = 0; bool ok = vita_saved_some(CardPath(map), whole, sizeof(CardHead) + SAVE_ROOM, &n); const CardHead &h = *(const CardHead *)whole;
    ok = ok && n > (int)sizeof h && !memcmp(h.magic, "BO1SAVE", 8) && h.stamp == g_vitaBuild && h.bytes == n - (int)sizeof h && h.header.bodySize == h.bytes && h.header.mapChecksum == g_spSaveMapChecksum && !I_stricmp(h.header.mapName, map);
    if (ok) { save->header = h.header; memcpy(save->memFile[0].buffer, whole + sizeof h, h.bytes); save->state = SP_SAVE_STATE_COMMITTED; } free(whole); printf("VITA checkpoint: the card's for %s %s (%d bytes)\n", map, ok ? "is good" : "cannot be used", n); return ok;
}
#endif
