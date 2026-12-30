// mod (vita): the script functions of the campaign's missions that neither the multiplayer tables nor the Zombies lanes
// have, and the objective functions the way the campaign keeps them (one text record per objective instead of
// multiplayer's objective_t alone). In a mission this table is searched FIRST (scr_sp_tables.cpp), otherwise never.
// Bodies after T5-Jool's reconstruction of the campaign program (GPL-3.0, see README), checked against the owner's
// BlackOpsZm.exe with tools/sp.py.
#include <climits>
#include <cmath>
#include <game_mp/actor_mp.h>
#include "g_sp_ext.h"
#include "scr_sp_tables.h"
#include "g_scr_sp_entity.h"
#include "g_sp_levelstart.h"
#include "actor_sp_ext.h"
#include "actor_human_sp.h"
#include "g_sp_campaign.h"
#include "g_anim_commands_sp.h"
#include <game/g_scr_helicopter.h>
#include <game/g_vehicle_path.h>
#include <game_mp/g_scr_main_mp.h>
#include <game_mp/g_main_mp.h>
#include <game_mp/g_spawn_mp.h>
#include <game_mp/g_utils_mp.h>
#include <clientscript/cscr_vm.h>
#include <clientscript/cscr_stringlist.h>
#include <clientscript/scr_const.h>
#include <clientscript/cscr_animtree.h>
#include <bgame/bg_misc.h>
#include <bgame/bg_animation.h>
#include <bgame/bg_weapons_def.h>
#include <server/sv_game.h>
#include <server/sv_world.h>
#include <server_mp/server_mp.h>
#include <server_mp/sv_init_mp.h>
#include <xanim/xmodel.h>
#include <xanim/dobj.h>
#include <xanim/dobj_utils.h>
#include <xanim/xanim.h>
#include <qcommon/dobj_management.h>
#include <qcommon/common.h>
#include <game/g_weapon.h>
#include <game/g_missile.h>
#include <game/actor.h>
#include <game/actor_script_cmd.h>
#include "g_sp_savegame.h"
#include <game/actor_badplace.h>
#include <game/actor_exposed.h>
#include <game/actor_navigation.h>
#include <game/actor_scripted.h>
#include <game/actor_threat.h>
#include <game/g_actor_prone.h>
#include <game/turret.h>
#include <game/pathnode.h>
#include <game/g_scr_vehicle.h>
#include <physics/rope.h>
#include <universal/curve.h>
#include <qcommon/cmd.h>
#include <cgame/cg_weapons.h>
#include <universal/dvar.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include <universal/q_shared.h>
#include <gfx_d3d/r_scene.h>
#include <gfx_d3d/r_dpvs.h>
#include <gfx_d3d/r_init.h>
#include <stringed/stringed_hooks.h>

char g_spObjective[32][1024]; // the text records: state str org0..7 ent0..7 icon ring txt3d use3d col3d offx/y/z t
unsigned int g_spCellsOff[32]; // setcellinvisibleatpos: one bit per part of the map
int g_entsWithRopes[64]; // g_entsWithRopesCount: cm_load.cpp
unsigned __int16 g_spLookAtText[1024][2];
void G_SP_CampaignReset() { memset(g_spObjective, 0, sizeof g_spObjective); memset(g_spCellsOff, 0, sizeof g_spCellsOff); g_entsWithRopesCount = 0; }
static void Objective_Get(int i, char *to, int size) { I_strncpyz(to, g_spObjective[i], size); }
unsigned int g_spObjectiveSerial[32];
static void Objective_Put(int i, const char *s) { ++g_spObjectiveSerial[i]; I_strncpyz(g_spObjective[i], s ? s : "", sizeof g_spObjective[i]); }
static bool R_SetCellInvisible(int cell) { if ((unsigned)cell >= 1024) return false; g_spCellsOff[cell >> 5] |= 1u << (cell & 31); return true; }
static bool R_ClearCellForcedInvisible(int cell) { if ((unsigned)cell >= 1024) return false; g_spCellsOff[cell >> 5] &= ~(1u << (cell & 31)); return true; }
#define G_StoreAnimCommand_SP G_StoreAnimCommand
extern int g_spActorLimit;
void GScr_SetVehicleNodeEnabled(); // g_vehicle_path.cpp
bool g_spScriptUse; // a script seats somebody in a vehicle, not the use button (g_scr_vehicle.cpp)
extern TurretInfo turretInfoStore[VITA_TURRETS];
float g_spMapSunDirection[3]; // the worldspawn's "sundirection" (g_spawn_mp.cpp)
extern cCurve g_ropeCurve;
char __cdecl SEH_ReplaceDirective(int localClientNum, unsigned int *searchPos, unsigned int *dstLen, char *dstString, unsigned int dstSize);
static void SEH_LocalizeTextMessageWithBindings(int localClientNum, const char *input, const char *messageType, char *output, unsigned int size)
{
    const char *localized = SEH_LocalizeTextMessage(input, messageType, LOCMSG_SAFE);
    unsigned int length = strlen(localized);
    if (length + 1 > size)
        return;
    memcpy(output, localized, length + 1);
    unsigned int searchPos = 0;
    while (SEH_ReplaceDirective(localClientNum, &searchPos, &length, output, size))
        ;
}
extern threat_bias_t g_threatBias;
enum { SP_OBJECTIVE_PACKED_RGB = 0x1000000 };

static actor_s *Actor_TurretFromRef_SP(scr_entref_t ref)
{
    actor_s *self = ref.classnum ? NULL : g_entities[ref.entnum].actor;
    if (!self)
        Scr_ObjectError("not an actor", SCRIPTINSTANCE_SERVER);
    return self;
}
// SP 0x0048CD50, which keeps the two texts in the entity
static void __cdecl G_SPSetLookAtText(scr_entref_t entref)
{
    unsigned __int16 *text = g_spLookAtText[GetEntity(entref)->s.number];
    Scr_SetString(&text[0], Scr_GetConstString(0, SCRIPTINSTANCE_SERVER), SCRIPTINSTANCE_SERVER);
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER))
        Scr_SetString(&text[1], Scr_GetConstIString(1, SCRIPTINSTANCE_SERVER), SCRIPTINSTANCE_SERVER);
}
void G_SP_FreeLookAtText(int entity)
{
    if (g_spLookAtText[entity][0]) Scr_SetString(&g_spLookAtText[entity][0], 0, SCRIPTINSTANCE_SERVER);
    if (g_spLookAtText[entity][1]) Scr_SetString(&g_spLookAtText[entity][1], 0, SCRIPTINSTANCE_SERVER);
}
static void Nothing_F() {} // does nothing in the finished game either
static void Nothing_M(scr_entref_t) {}

static const char *G_GetObjectiveString_SP(unsigned int paramNum, char *message)
{
    const bool localized = Scr_GetType(paramNum, SCRIPTINSTANCE_SERVER) == 3;
    const char *text = localized ? Scr_GetIString(paramNum, SCRIPTINSTANCE_SERVER)
                                 : Scr_GetString(paramNum, SCRIPTINSTANCE_SERVER);
    const int length = strlen(text);
    if (localized)
    {
        if (length > 1)
        {
            for (int i = 0; i < length; ++i)
            {
                if (!I_isalnum(static_cast<signed char>(text[i])) && text[i] != '_')
                    Scr_ParamError(paramNum, va("Illegal localized string reference: %s (must contain only alpha-numeric characters and underscores", text), SCRIPTINSTANCE_SERVER);
            }
        }
    }
    else
    {
        for (int i = 0; i < length; ++i)
        {
            const signed char character = static_cast<signed char>(text[i]);
            if (character == 20 || character == 21 || character == 22)
                Scr_ParamError(paramNum, va("bad escape character (%i) present in string", character), SCRIPTINSTANCE_SERVER);
            if (I_isalpha(character))
            {
                if (loc_warnings->current.enabled)
                {
                    if (loc_warningsAsErrors->current.enabled)
                        Com_Error(ERR_LOCALIZATION, va("non-localized %s strings are not allowed to have letters in them: \"%s\"", "Objective String", text));
                    else
                        Com_PrintWarning(24, "WARNING: Non-localized %s string is not allowed to have letters in it. Must be changed over to a localized string: \"%s\"\n", "Objective String", text);
                    if (length + 14 >= 1024)
                        Scr_ParamError(paramNum, va("%s is too long. Max length is %i\n", "Objective String", 1024), SCRIPTINSTANCE_SERVER);
                    memcpy(message, "UNLOCALIZED: ", 13);
                    memcpy(message + 13, text, length + 1);
                    text = message;
                }
                break;
            }
        }
    }
    if (length >= 1024)
        Scr_Error(va("Objective strings is too long (> %i): %s\n", 1023, text), SCRIPTINSTANCE_SERVER);
    if (!Info_Validate(const_cast<char *>(text)) || strchr(text, '\\'))
        Scr_Error(va("Objective strings can not have a \", a ;, or a \\ in them. Illegal objective string: %s\n", text), SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < length; ++i)
    {
        const unsigned char character = static_cast<unsigned char>(text[i]);
        if (character < 32 || character >= 127)
            Scr_Error(va("Illegal character '%c'(ascii %i) in objective string: %s\n",
                static_cast<signed char>(character), character, text), SCRIPTINSTANCE_SERVER);
    }
    return text;
}

static int G_GetObjectiveIconIndex_SP(unsigned int paramNum)
{
    const char *name = Scr_GetString(paramNum, SCRIPTINSTANCE_SERVER);
    int length = 0;
    for (; name[length]; ++length)
    {
        const signed char character = static_cast<signed char>(name[length]);
        if (character <= 31 || character >= 127)
        {
            Scr_ParamError(3, va("Illegal character '%c'(ascii %i) in objective icon name: %s\n",
                static_cast<int>(character), static_cast<unsigned char>(character), name), SCRIPTINSTANCE_SERVER);
        }
    }
    if (length >= 64)
        Scr_ParamError(3, va("Objective icon name is too long (> %i): %s\n", 63, name), SCRIPTINSTANCE_SERVER);
    return G_MaterialIndex(name);
}

static void G_SetObjectiveIconConfig_SP(char *config, unsigned int paramNum)
{
    Info_SetValueForKey(config, "icon", va("%i", G_GetObjectiveIconIndex_SP(paramNum)));
}

static bool G_SendObjectiveNotification_SP(unsigned short stateName, const char *message, int clientNum)
{
    if (zombiemode->current.enabled)
        return false;
    if (stateName == scr_const.active || stateName == scr_const.current)
    {
        SV_GameSendServerCommand(clientNum, SV_CMD_RELIABLE, va("%c \"%i\" \"%s\"", 'V', 0, message));
    }
    else if (stateName == scr_const.done || stateName == scr_const.failed)
    {
        SV_GameSendServerCommand(clientNum, SV_CMD_RELIABLE, va("%c \"%i\"", 'V', stateName == scr_const.done ? 1 : 2));
    }
    else
    {
        return false;
    }
    return true;
}

static void G_AddObjective_SP(unsigned int firstParam, int teamNum)
{
    const unsigned int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    if (count < firstParam + 2)
        Scr_Error("objective_add needs at least the first two parameters out of its parameter list of: index state [string] [position]\n", SCRIPTINSTANCE_SERVER);
    const int index = Scr_GetInt(firstParam, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[1025];
    char message[1024];
    Objective_Get(index, config, 1024);
    const unsigned short stateName = Scr_GetConstString(firstParam + 1, SCRIPTINSTANCE_SERVER);
    objectiveState_t state;
    if (!ObjectiveStateIndexFromString(&state, stateName))
        Scr_Error(va("Illegal objective state \"%s\". Valid states are \"empty\", \"active\", \"invisible\", \"done\", \"current\", \"failed\"\n",
            Scr_GetString(firstParam + 1, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
    Info_SetValueForKey(config, "state", va("%i", state));
    objective_t *obj = &level.objectives[index];
    ClearObjective_OnEntity(obj);
    obj->state = state;
    obj->alt_3D_text = NULL;
    obj->use3D = 0;
    const char *text = "GAME_OBJECTIVESUPDATED";
    if (count > firstParam + 2)
    {
        text = G_GetObjectiveString_SP(firstParam + 2, message);
        Info_SetValueForKey(config, "str", text);
        if (count > firstParam + 3)
        {
            const unsigned int positionParam = firstParam + 3;
            if (Scr_GetType(positionParam, SCRIPTINSTANCE_SERVER) == 4)
            {
                float position[3];
                Scr_GetVector(positionParam, position, SCRIPTINSTANCE_SERVER);
                int coordinates[3];
                for (int i = 0; i < 3; ++i)
                    coordinates[i] = position[i] >= -2147483648.0f && position[i] < 2147483648.0f ? (int)position[i] : INT_MIN;
                Info_SetValueForKey(config, "org0", va("%i %i %i", coordinates[0], coordinates[1], coordinates[2]));
                Info_RemoveKey(config, "ent0");
                Vec3Copy(position, obj->origin);
            }
            else
            {
                gentity_s *entity = Scr_GetEntity(positionParam);
                Info_SetValueForKey(config, "ent0", va("%i", entity->s.number));
                Info_RemoveKey(config, "org0");
                obj->entNum = entity->s.number;
            }
            if (count > firstParam + 4)
            {
                G_SetObjectiveIconConfig_SP(config, firstParam + 4);
                SetObjectiveIcon(obj, firstParam + 4);
            }
        }
    }
    if (teamNum == -1)
    {
        Objective_Put(index, config);
        SV_GameSendServerCommand(-1, SV_CMD_CAN_IGNORE, va("%c \"%i\"", 'J', 3));
        G_SendObjectiveNotification_SP(stateName, text, -1);
        obj->teamNum = 0;
    }
    else
    {
        Info_SetValueForKey(config, "t", va("%i", teamNum));
        obj->teamNum = teamNum;
        Objective_Put(index, config);
        for (int clientNum = 0; clientNum < com_maxclients->current.integer; ++clientNum)
        {
            gentity_s *entity = &g_entities[clientNum];
            if (svs.clients[clientNum].header.state >= CS_CONNECTED && entity->client && entity->client->sess.cs.team == teamNum)
            {
                SV_GameSendServerCommand(clientNum, SV_CMD_CAN_IGNORE, va("%c \"%i\"", 'J', 3));
                G_SendObjectiveNotification_SP(stateName, text, clientNum);
            }
        }
    }
}

static void SP_Scr_Objective_Add()
{
    G_AddObjective_SP(0, -1);
}

static void SP_GScr_Objective_Team()
{
    const char *v0; // eax
    char *v1; // eax
    const char *v2; // eax
    objective_t *obj; // [esp+0h] [ebp-Ch]
    unsigned __int16 team; // [esp+4h] [ebp-8h]
    int objNum; // [esp+8h] [ebp-4h]

    objNum = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if ( (unsigned int)objNum >= 0x20 )
    {
        v0 = va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", objNum, 31);
        Scr_ParamError(0, v0, SCRIPTINSTANCE_SERVER);
    }
    obj = &level.objectives[objNum];
    team = (unsigned __int16)Scr_GetConstString(1u, SCRIPTINSTANCE_SERVER);
    if ( team == scr_const.allies )
    {
        obj->teamNum = 2;
    }
    else if ( team == scr_const.axis )
    {
        obj->teamNum = 1;
    }
    else if ( team == scr_const.none )
    {
        obj->teamNum = 0;
    }
    else
    {
        v1 = SL_ConvertToString(team, SCRIPTINSTANCE_SERVER);
        v2 = va("Illegal team string '%s'. Must be allies, axis, or none.", v1);
        Scr_ParamError(1u, v2, SCRIPTINSTANCE_SERVER);
    }
}

static void SP_Scr_Objective_Delete()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[4];
    Objective_Get(index, config, sizeof(config));
    config[0] = 0;
    Objective_Put(index, config);
    ClearObjective_OnEntity(&level.objectives[index]);
    ClearObjective(&level.objectives[index]);
}

static void SP_Scr_Objective_State()
{
    int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if ((unsigned int)index >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[1024];
    Objective_Get(index, config, sizeof(config));
    unsigned short stateName = Scr_GetConstString(1, SCRIPTINSTANCE_SERVER);
    objectiveState_t state;
    if (!ObjectiveStateIndexFromString(&state, stateName))
    {
        Scr_Error(va("Illegal objective state \"%s\". Valid states are \"empty\", \"active\", \"invisible\", \"done\", \"current\", \"failed\"\n",
            Scr_GetString(1, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
    }
    Info_SetValueForKey(config, "state", va("%i", state));
    Objective_Put(index, config);
    objective_t *obj = &level.objectives[index];
    obj->state = state;
    if (state == OBJST_EMPTY || state == OBJST_INVISIBLE)
        ClearObjective_OnEntity(obj);
    G_SendObjectiveNotification_SP(stateName, "GAME_OBJECTIVESUPDATED", -1);
}

static void SP_Scr_Objective_Position()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[1025];
    Objective_Get(index, config, 1024);
    const bool vectorPosition = Scr_GetType(1, SCRIPTINSTANCE_SERVER) == 4;
    int coordinates[3];
    if (vectorPosition)
    {
        float position[3];
        Scr_GetVector(1, position, SCRIPTINSTANCE_SERVER);
        for (int i = 0; i < 3; ++i)
            coordinates[i] = position[i] >= -2147483648.0f && position[i] < 2147483648.0f ? (int)position[i] : INT_MIN;
        Info_SetValueForKey(config, "org0", va("%i %i %i", coordinates[0], coordinates[1], coordinates[2]));
        Info_RemoveKey(config, "ent0");
    }
    else
    {
        gentity_s *entity = Scr_GetEntity(1);
        Info_SetValueForKey(config, "ent0", va("%i", entity->s.number));
        Info_RemoveKey(config, "org0");
    }
    Objective_Put(index, config);
    objective_t *obj = &level.objectives[index];
    ClearObjective_OnEntity(obj);
    if (vectorPosition)
    {
        for (int i = 0; i < 3; ++i)
            obj->origin[i] = (float)coordinates[i];
    }
}

static void G_SetCurrentObjectives_SP()
{
    const int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    int makeCurrent[32];
    memset(makeCurrent, 0, sizeof(makeCurrent));
    for (int i = 0; i < count; ++i)
    {
        const int index = Scr_GetInt(i, SCRIPTINSTANCE_SERVER);
        if (static_cast<unsigned int>(index) >= 32)
            Scr_ParamError(i, va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
        makeCurrent[index] = 1;
    }
    for (int i = 0; i < 32; ++i)
    {
        if (makeCurrent[i])
            level.objectives[i].state = OBJST_CURRENT;
        else if (level.objectives[i].state == OBJST_CURRENT)
            level.objectives[i].state = OBJST_ACTIVE;
    }
}

static void SP_Scr_Objective_Current()
{
    const int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    int makeCurrent[32];
    memset(makeCurrent, 0, sizeof(makeCurrent));
    for (int i = 0; i < count; ++i)
    {
        const int index = Scr_GetInt(i, SCRIPTINSTANCE_SERVER);
        if (static_cast<unsigned int>(index) >= 32)
            Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
        makeCurrent[index] = 1;
    }
    char config[1025];
    for (int i = 0; i < 32; ++i)
    {
        Objective_Get(i, config, 1024);
        const char *value = Info_ValueForKey(config, "state");
        const int state = value[0] ? atoi(value) : 0;
        if (makeCurrent[i] ? state != OBJST_CURRENT : state == OBJST_CURRENT)
        {
            Info_SetValueForKey(config, "state", va("%i", makeCurrent[i] ? OBJST_CURRENT : OBJST_ACTIVE));
            Objective_Put(i, config);
        }
    }
    G_SetCurrentObjectives_SP();
    G_SendObjectiveNotification_SP(scr_const.current, "GAME_OBJECTIVESUPDATED", -1);
}

static void SP_Scr_Objective_Icon()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_ParamError(0, va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[1024];
    Objective_Get(index, config, sizeof(config));
    G_SetObjectiveIconConfig_SP(config, 1);
    Objective_Put(index, config);
    SetObjectiveIcon(&level.objectives[index], 1);
}

static void Scr_ValidateObjectiveString_SP(char *string)
{
    const int length = strlen(string);
    if (length >= 1024)
        Scr_Error(va("Objective strings is too long (> %i): %s\n", 1023, string), SCRIPTINSTANCE_SERVER);
    if (!Info_Validate(string) || strchr(string, '\\'))
        Scr_Error(va("Objective strings can not have a \", a ;, or a \\ in them. Illegal objective string: %s\n", string), SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < length; ++i)
    {
        const unsigned char character = static_cast<unsigned char>(string[i]);
        if ((character < 32 && character != 20 && character != 21) || character >= 127)
            Scr_Error(va("Illegal character '%c'(ascii %i) in objective string: %s\n",
                static_cast<signed char>(character), character, string), SCRIPTINSTANCE_SERVER);
    }
}

static void Scr_Objective_Set3D_SP()
{
    const unsigned int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    objective_t *obj = &level.objectives[index];
    obj->use3D = 0;
    obj->color = 0;
    char config[1025];
    char message[1024];
    message[0] = 0;
    float offset[3] = {};
    Objective_Get(index, config, 1024);
    switch (count)
    {
    case 6:
        Scr_GetVector(5, offset, SCRIPTINSTANCE_SERVER);
        [[fallthrough]];
    case 5:
    {
        const int menu = Scr_GetInt(4, SCRIPTINSTANCE_SERVER);
        const unsigned int selection = menu < 0 ? 0 : static_cast<unsigned int>(menu) + 1;
        obj->use3D |= (selection & 15) << 1;
        [[fallthrough]];
    }
    case 4:
        Scr_ConstructMessageString(3, 3, "Objective String", message, sizeof(message));
        Scr_ValidateObjectiveString_SP(message);
        [[fallthrough]];
    case 3:
    {
        if (Scr_GetType(2, SCRIPTINSTANCE_SERVER) == VAR_VECTOR)
        {
            float rgb[3];
            Scr_GetVector(2, rgb, SCRIPTINSTANCE_SERVER);
            obj->color = SP_OBJECTIVE_PACKED_RGB;
            for (int i = 0; i < 3; ++i)
            {
                if (!std::isfinite(rgb[i]) || rgb[i] < 0.0f || rgb[i] > 1.0f)
                    Scr_ParamError(2, "Objective color components must be between 0 and 1", SCRIPTINSTANCE_SERVER);
                obj->color |= static_cast<int>(rgb[i] * 255.0f + 0.5f) << (16 - i * 8);
            }
        }
        else
        {
            const char *color = Scr_GetString(2, SCRIPTINSTANCE_SERVER);
            if (!I_stricmp(color, "white"))
                obj->color = 1;
            else if (!I_stricmp(color, "red"))
                obj->color = 2;
            else if (!I_stricmp(color, "green"))
                obj->color = 3;
            else if (!I_stricmp(color, "blue"))
                obj->color = 4;
            else if (!I_stricmp(color, "ltblue"))
                obj->color = 5;
        }
        [[fallthrough]];
    }
    case 2:
        obj->use3D |= Scr_GetInt(1, SCRIPTINSTANCE_SERVER) & 1;
        break;
    default:
        Scr_Error(va("Invalid argument count. Expected 2-6, given %d\n", count), SCRIPTINSTANCE_SERVER);
        break;
    }
    Info_SetValueForKey(config, "txt3d", message);
    Info_SetValueForKey(config, "use3d", va("%i", obj->use3D));
    Info_SetValueForKey(config, "col3d", va("%i", obj->color));
    const char *offsetKeys[] = { "offx", "offy", "offz" };
    for (int i = 0; i < 3; ++i)
    {
        const int coordinate = offset[i] >= -2147483648.0f && offset[i] < 2147483648.0f ? (int)offset[i] : INT_MIN;
        Info_SetValueForKey(config, offsetKeys[i], va("%i", coordinate));
    }
    Objective_Put(index, config);
}

static void Scr_Objective_String_SP()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[1025];
    char message[1024];
    Objective_Get(index, config, 1024);
    const int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    Scr_ConstructMessageString(1, count - 1, "Objective String", message, sizeof(message));
    Scr_ValidateObjectiveString_SP(message);
    Info_SetValueForKey(config, "str", message);
    Objective_Put(index, config);
    const char *value = Info_ValueForKey(config, "state");
    const int state = value[0] ? atoi(value) : 0;
    if (static_cast<unsigned int>(state) >= 6)
        return;
    const unsigned short states[] = {
        scr_const.empty, scr_const.active, scr_const.invisible,
        scr_const.done, scr_const.current, scr_const.failed
    };
    const unsigned short stateName = states[state];
    if (stateName != scr_const.done)
        G_SendObjectiveNotification_SP(stateName, message, -1);
}

static void GScr_SetCellVisibleAtPos_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1 || Scr_GetType(0, SCRIPTINSTANCE_SERVER) != VAR_VECTOR)
    {
        Scr_Error("invalid call to SetCellVisibleAtPos. Check doc for correct usage!", SCRIPTINSTANCE_SERVER);
        return;
    }
    float origin[3];
    Scr_GetVector(0, origin, SCRIPTINSTANCE_SERVER);
    if (!R_ClearCellForcedInvisible(R_CellForPoint(origin)))
        Scr_Error(va("SetCellVisibleAtPos failed. Pos not in valid cell (%.2f,%.2f,%.2f)\n",
            origin[0], origin[1], origin[2]), SCRIPTINSTANCE_SERVER);
}

static void Scr_Objective_AdditionalPosition_SP()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    const int positionIndex = Scr_GetInt(1, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(positionIndex) >= 8)
        Scr_Error(va("index %i is an illegal position index. Valid indexes are 0 to %i\n", positionIndex, 7), SCRIPTINSTANCE_SERVER);
    char config[1025];
    char key[8];
    Objective_Get(index, config, 1024);
    if (Scr_GetType(2, SCRIPTINSTANCE_SERVER) == VAR_VECTOR)
    {
        float position[3];
        Scr_GetVector(2, position, SCRIPTINSTANCE_SERVER);
        int coordinates[3];
        for (int i = 0; i < 3; ++i)
            coordinates[i] = position[i] >= -2147483648.0f && position[i] < 2147483648.0f ? (int)position[i] : INT_MIN;
        Com_sprintf(key, sizeof(key), "org%d", positionIndex);
        Info_SetValueForKey(config, key, va("%i %i %i", coordinates[0], coordinates[1], coordinates[2]));
        Com_sprintf(key, sizeof(key), "ent%d", positionIndex);
    }
    else
    {
        gentity_s *ent = Scr_GetEntity(2);
        Com_sprintf(key, sizeof(key), "ent%d", positionIndex);
        Info_SetValueForKey(config, key, va("%i", ent->s.number));
        Com_sprintf(key, sizeof(key), "org%d", positionIndex);
    }
    Info_RemoveKey(config, key);
    Objective_Put(index, config);
}

static void __cdecl GScr_ItemWeaponSetOptions_SP(scr_entref_t entref)
{
    gentity_s *item = GetEntity(entref);
    if (item->s.eType != ET_ITEM)
        Scr_Error("Entity is not an item.", SCRIPTINSTANCE_SERVER);
    if (bg_itemlist[item->s.un3.item].giType != IT_WEAPON)
        Scr_Error("Item entity is not a weapon.", SCRIPTINSTANCE_SERVER);
    item->s.renderOptions.i = Scr_GetInt(0, SCRIPTINSTANCE_SERVER) & 0x3F;
}

static void GScr_SetCellInvisibleAtPos_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1 || Scr_GetType(0, SCRIPTINSTANCE_SERVER) != VAR_VECTOR)
    {
        Scr_Error("invalid call to SetCellInvisibleAtPos. Check doc for correct usage!", SCRIPTINSTANCE_SERVER);
        return;
    }
    float origin[3];
    Scr_GetVector(0, origin, SCRIPTINSTANCE_SERVER);
    if (!R_SetCellInvisible(R_CellForPoint(origin)))
        Scr_Error(va("SetCellInvisibleAtPos failed. Pos not in valid cell (%.2f,%.2f,%.2f)\n",
            origin[0], origin[1], origin[2]), SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_BulletTracer_SP()
{
    float start[3], end[3];
    Scr_GetVector(0, start, SCRIPTINSTANCE_SERVER);
    Scr_GetVector(1, end, SCRIPTINSTANCE_SERVER);
    // SP sends an event that ends in this call; here the picture is in the same program
    CG_SpawnTracer(0, start, end, Scr_GetNumParam(SCRIPTINSTANCE_SERVER) == 3 && Scr_GetInt(2, SCRIPTINSTANCE_SERVER), 0.0f, 0.0f);
}

static void __cdecl Scr_CreateRope_SP()
{
    int argc = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    if (argc < 3)
        Scr_Error("Incorrect number of parameters", SCRIPTINSTANCE_SERVER);
    float start[3], end[3];
    Scr_GetVector(0, start, SCRIPTINSTANCE_SERVER);
    Scr_GetVector(1, end, SCRIPTINSTANCE_SERVER);
    float length = Scr_GetFloat(2, SCRIPTINSTANCE_SERVER);
    if (length < 0.0f)
        Scr_ParamError(1, "length is negative", SCRIPTINSTANCE_SERVER);
    if (g_totalRopeCount >= 300)
    {
        Scr_AddInt(g_totalRopeCount, SCRIPTINSTANCE_SERVER);
        return;
    }
    int entity_index = ENTITYNUM_NONE;
    unsigned int bone_name = 0;
    int health = 0;
    if (argc > 3)
    {
        gentity_s *entity = Scr_GetEntity(3);
        entity_index = entity->s.number;
        if (argc > 4)
            bone_name = Scr_GetConstLowercaseString(4, SCRIPTINSTANCE_SERVER);
        int i;
        for (i = 0; i < g_entsWithRopesCount; ++i)
        {
            if (g_entsWithRopes[i] == entity->s.number)
                break;
        }
        if (i == g_entsWithRopesCount)
        {
            if (g_entsWithRopesCount < 64)
                g_entsWithRopes[g_entsWithRopesCount++] = entity->s.number;
            else
                Com_Error(ERR_DROP, "Too many entity rope to entity anchors.\n");
        }
    }
    if (argc > 5)
        health = Scr_GetInt(5, SCRIPTINSTANCE_SERVER);
    if (argc > 6)
    {
        Scr_GetEntity(6);
        if (argc > 7)
            Scr_GetConstLowercaseString(7, SCRIPTINSTANCE_SERVER);
    }
    const int integer_length = length >= -2147483648.0f && length < 2147483648.0f ? (int)length : INT_MIN;
    SV_GameSendServerCommand(-1, SV_CMD_RELIABLE,
        va("%c %d %d %d %1.1f %1.1f %1.1f %1.1f %1.1f %1.1f %d %d %d",
            0x23, 0x4e, g_totalRopeCount, integer_length,
            start[0], start[1], start[2], end[0], end[1], end[2], entity_index, bone_name, health));
    Scr_AddInt(g_totalRopeCount, SCRIPTINSTANCE_SERVER);
    ++g_totalRopeCount;
}

static void __cdecl Scr_RopeRemoveAnchor_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 2)
        Scr_Error("Incorrect number of parameters.", SCRIPTINSTANCE_SERVER);
    int rope_index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    float fraction = Scr_GetFloat(1, SCRIPTINSTANCE_SERVER);
    if (fraction < 0.0f || fraction > 1.0f)
        Scr_Error("The fraction must be between 0 and 1", SCRIPTINSTANCE_SERVER);
    SV_GameSendServerCommand(-1, SV_CMD_RELIABLE, va("%c %d %d %1.1f", 0x23, 0x56, rope_index, fraction));
}

static void GScr_IsWeaponOverheating_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ObjectError(va("entity %i is not a player", entref.entnum), SCRIPTINSTANCE_SERVER);

    const int returnHeat = Scr_GetNumParam(SCRIPTINSTANCE_SERVER)
        ? Scr_GetInt(0, SCRIPTINSTANCE_SERVER) : 0;
    const playerState_s *ps = &ent->client->ps;
    if (ps->eFlags & 0x4000)
    {
        gentity_s *vehicleEnt = &g_entities[ps->viewlocked_entNum];
        const scr_vehicle_s *vehicle = vehicleEnt->scr_vehicle;
        const vehicle_info_t *info = BG_GetVehicleInfo(vehicle->infoIdx);
        const VehicleTurret *turret;
        const unsigned int gunnerIndex = static_cast<unsigned int>(ps->vehiclePos) - 1u;
        if (gunnerIndex <= 3u)
        {
            turret = &vehicle->gunnerTurrets[gunnerIndex];
        }
        else
        {
            if (ps->vehiclePos)
            {
                Scr_AddInt(0, SCRIPTINSTANCE_SERVER);
                return;
            }
            if (static_cast<unsigned char>(vehicleEnt->s.weapon) || info->driverControlledGunPos < 0)
                turret = &vehicle->turret;
            else
                turret = &vehicle->gunnerTurrets[info->driverControlledGunPos];
        }
        if (returnHeat)
            Scr_AddFloat(turret->heatVal, SCRIPTINSTANCE_SERVER);
        else
            Scr_AddInt(turret->overheating, SCRIPTINSTANCE_SERVER);
        return;
    }
    if (ps->eFlags & 0x300)
    {
        const TurretInfo *turret = g_entities[ps->viewlocked_entNum].pTurretInfo;
        Scr_AddInt(turret ? turret->overheating : 0, SCRIPTINSTANCE_SERVER);
        return;
    }
    Scr_AddInt(BG_PlayerWeaponOverheating(ps, static_cast<unsigned char>(ps->weapon)) ? 1 : 0,
        SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_BypassSledgehammer_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (ent->client)
    {
        Scr_Error("BypassSledgehammer called on a player.", SCRIPTINSTANCE_SERVER);
        return;
    }
    ent->s.lerp.eFlags2 |= 0x20000u;
}

static void __cdecl GScr_DisableClientLinkTo_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    ent->r.svFlags |= 0x200u;
}

static void __cdecl Scr_SetEnableNode()
{
    pathnode_t *node;
    int enable;
    int numParam;

    enable = 1;
    numParam = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    if ( numParam != 1 )
    {
        if ( numParam != 2 )
            return; // retail falls through to a write through a null node here
        enable = Scr_GetInt(1u, SCRIPTINSTANCE_SERVER);
    }
    node = Scr_GetPathnode(0, SCRIPTINSTANCE_SERVER);
    if ( enable )
        node->constant.spawnflags &= ~0x200u;
    else
        node->constant.spawnflags |= 0x200u;
}

static void __cdecl Scr_RopeAddEntityAnchor_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 4)
        Scr_Error("Incorrect number of parameters", SCRIPTINSTANCE_SERVER);
    int rope_index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    float fraction = Scr_GetFloat(1, SCRIPTINSTANCE_SERVER);
    if (fraction < 0.0f || fraction > 1.0f)
        Scr_Error("The fraction must be between 0 and 1", SCRIPTINSTANCE_SERVER);
    gentity_s *entity = Scr_GetEntity(2);
    if (!entity || !entity->r.inuse)
        Scr_Error("Bad entity specified", SCRIPTINSTANCE_SERVER);
    float position[3];
    Scr_GetVector(3, position, SCRIPTINSTANCE_SERVER);
    SV_GameSendServerCommand(-1, SV_CMD_RELIABLE,
        va("%c %d %d %1.1f, %d, %1.1f, %1.1f, %1.1f", 0x23, 0x55, rope_index,
            fraction, entity->s.number, position[0], position[1], position[2]));
}

static void __cdecl ActorCmd_Shoot_SP(scr_entref_t entref)
{
    actor_s *self = !entref.classnum ? g_entities[entref.entnum].actor : nullptr;
    if (!self)
    {
        Scr_ObjectError("not an actor", SCRIPTINSTANCE_SERVER);
        return;
    }
    float accuracyMod = 1.0f;
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) == 1)
    {
        accuracyMod = Scr_GetFloat(0, SCRIPTINSTANCE_SERVER);
        if (accuracyMod < 0.0f)
            Scr_ParamError(0, "accuracy mod must be nonnegative", SCRIPTINSTANCE_SERVER);
    }
    float target[3];
    const float *targetPosition = nullptr;
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) >= 2)
    {
        Scr_GetVector(1, target, SCRIPTINSTANCE_SERVER);
        targetPosition = target;
    }
    Actor_Shoot_SP(self, accuracyMod, targetPosition, 1);
}

static void __cdecl GScr_PlayerAnimScriptEvent_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    ent->client->ps.pm_flags |= 0x100000u;
    ent->client->ps.scriptedAnim = BG_StringHashValue(Scr_GetString(0, SCRIPTINSTANCE_SERVER));
}

static void __cdecl GScr_GetTimeScale_SP()
{
    Scr_AddFloat(com_timescale->current.value, SCRIPTINSTANCE_SERVER);
}

static void Scr_Objective_AdditionalCurrent_SP()
{
    const int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    int makeCurrent[32];
    memset(makeCurrent, 0, sizeof(makeCurrent));
    for (int i = 0; i < count; ++i)
    {
        const int index = Scr_GetInt(i, SCRIPTINSTANCE_SERVER);
        if (static_cast<unsigned int>(index) >= 32)
            Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
        makeCurrent[index] = 1;
    }
    char config[1025];
    for (int i = 0; i < 32; ++i)
    {
        Objective_Get(i, config, 1024);
        const char *value = Info_ValueForKey(config, "state");
        const int state = value[0] ? atoi(value) : 0;
        if (makeCurrent[i] && state != OBJST_CURRENT)
        {
            Info_SetValueForKey(config, "state", va("%i", OBJST_CURRENT));
            Objective_Put(i, config);
        }
    }
    G_SendObjectiveNotification_SP(scr_const.current, "GAME_OBJECTIVESUPDATED", -1);
}

static void __cdecl Scr_RopeSetParam_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 3)
        Scr_Error("Incorrect number of parameters", SCRIPTINSTANCE_SERVER);
    int rope_index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    const char *parameter = Scr_GetString(1, SCRIPTINSTANCE_SERVER);
    if (!I_stricmp(parameter, "width"))
    {
        float width = Scr_GetFloat(2, SCRIPTINSTANCE_SERVER);
        SV_GameSendServerCommand(-1, SV_CMD_RELIABLE, va("%c %d %d %d %1.1f", 0x23, 0x54, rope_index, 1, width));
    }
}

static void G_SetAnimRateComplete_SP(gentity_s *ent, XAnimTree_s *tree, float rate, unsigned int infoIndex)
{
    XAnim_s *anims = XAnimGetAnims(tree);
    XAnimInfo *info = GetAnimInfo(infoIndex);
    if (info->next)
        G_SetAnimRateComplete_SP(ent, tree, rate, info->next);
    if (info->children)
        G_SetAnimRateComplete_SP(ent, tree, rate, info->children);
    if (XAnimIsPrimitive(anims, info->animIndex))
    {
        info->state.rate = rate;
        G_StoreAnimCommand_SP(ent, tree, 3, info->animIndex, 0, info->state.goalWeight, info->state.goalTime, rate, 1);
    }
}

static void GScr_SetAnimRateComplete_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    XAnimTree_s *tree = GScr_GetEntAnimTree(ent);
    if (!tree || !tree->children)
        return;
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1)
        Scr_Error("SetAnimRateComplete: Wrong param count, should be 1", SCRIPTINSTANCE_SERVER);
    const float rate = Scr_GetFloat(0, SCRIPTINSTANCE_SERVER);
    if (rate < 0.0f)
        Scr_ParamError(0, "SetAnimRateComplete: must set nonnegative animRate", SCRIPTINSTANCE_SERVER);
    G_SetAnimRateComplete_SP(ent, tree, rate, tree->children);
    G_FlagAnimForUpdate(ent);
}

static int GScr_GetThreatBiasGroupIndex_SP(unsigned __int16 groupName)
{
    for ( int groupIndex = 0; groupIndex < g_threatBias.threatGroupCount; ++groupIndex )
    {
        if ( g_threatBias.groupName[groupIndex] == groupName )
            return groupIndex;
    }
    return -1;
}

static void __cdecl GScr_SetIgnoreMeGroup_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 2)
        Scr_ParamError(0, "setignoremegroup [group for] [group ignoring]", SCRIPTINSTANCE_SERVER);

    const int groupFor = GScr_GetThreatBiasGroupIndex_SP(Scr_GetConstString(0, SCRIPTINSTANCE_SERVER));
    const int groupIgnoring = GScr_GetThreatBiasGroupIndex_SP(Scr_GetConstString(1, SCRIPTINSTANCE_SERVER));
    if (groupFor < 0)
    {
        Scr_Error(va("Invalid threat bias group '%s'.\n", Scr_GetString(0, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
        return;
    }
    if (groupIgnoring < 0)
    {
        Scr_Error(va("Invalid threat bias group '%s'.\n", Scr_GetString(1, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
        return;
    }
    g_threatBias.threatTable[groupFor][groupIgnoring] = (-2147483647 - 1);
}

static int GScr_GetGrenadeFuseTime(unsigned int index)
{
    double time = Scr_GetFloat(index, SCRIPTINSTANCE_SERVER) * 1000.0;
    return time >= -2147483648.0 && time < 2147483648.0 ? (int)time : INT_MIN;
}

static void __cdecl GScr_SPMethod_MagicGrenade(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if ( !ent->actor )
        Scr_Error("MagicGrenade only supports actors.\n", SCRIPTINSTANCE_SERVER);
    if ( Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 2
        && Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 3 )
        Scr_Error("<actor> MagicGrenade <origin> <target position> [time to blow (seconds)].\n", SCRIPTINSTANCE_SERVER);

    float origin[3], target[3], velocity[3];
    Scr_GetVector(0, origin, SCRIPTINSTANCE_SERVER);
    Scr_GetVector(1, target, SCRIPTINSTANCE_SERVER);
    if ( !Actor_Grenade_GetMagicVelocity_SP(ent->actor, origin, target, velocity) )
    {
        Com_PrintWarning(24, "MagicGrenade: None of the methods worked (probably distance or blocked)...need a good failsafe or remove this print?\n");
        return;
    }
    const int time = Scr_GetNumParam(SCRIPTINSTANCE_SERVER) == 3 ? GScr_GetGrenadeFuseTime(2) : 5000;
    const int weaponIndex = ent->actor->iGrenadeWeaponIndex;
    if ( !weaponIndex )
        Scr_Error(va("Actor [%s] doesn't have a grenade weapon set.",
            SL_ConvertToString(ent->classname, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);

    gentity_s *grenade = G_FireGrenade(ent, origin, velocity, weaponIndex, 0, 1, time);
    grenade->r.ownerNum.setEnt(NULL);
    grenade->parent.setEnt(NULL);
    Scr_AddEntity(grenade, SCRIPTINSTANCE_SERVER);
}

static int __cdecl GScr_GetAITeamFlag_SP(const char *team, const char *functionName)
{
    if ( !I_stricmp(team, "axis") )
        return 1 << TEAM_AXIS;
    if ( !I_stricmp(team, "allies") )
        return 1 << TEAM_ALLIES;
    if ( !I_stricmp(team, "neutral") )
        return 1 << TEAM_SPECTATOR;
    if ( !I_stricmp(team, "all") )
        return (1 << TEAM_AXIS) | (1 << TEAM_ALLIES) | (1 << TEAM_SPECTATOR);

    Scr_Error(
        va("unknown team '%s' in %s (should be axis, allies, or neutral)", team, functionName),
        SCRIPTINSTANCE_SERVER);
    return 0;
}

static void __cdecl GScr_GetSpawnerTeamArray_SP()
{
    unsigned int teamFlags = 0;
    for (unsigned int i = 0; i < static_cast<unsigned int>(Scr_GetNumParam(SCRIPTINSTANCE_SERVER)); ++i)
        teamFlags |= GScr_GetAITeamFlag_SP(Scr_GetString(i, SCRIPTINSTANCE_SERVER), "getspawnerteamarray");
    if (!teamFlags)
        Scr_Error("no team was specified - use getspawnerarray instead", SCRIPTINSTANCE_SERVER);

    Scr_MakeArray(SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < level.num_entities; ++i)
    {
        gentity_s *ent = &level.gentities[i];
        if (!ent->r.inuse || ent->s.eType != ET_ACTOR_SPAWNER)
            continue;
        if (!(teamFlags & (1u << (ent->spawner.team & 31))))
            continue;
        Scr_AddEntity(ent, SCRIPTINSTANCE_SERVER);
        Scr_AddArray(SCRIPTINSTANCE_SERVER);
    }
}

static void GScr_SetPhysicsGravityDir_SP()
{
    float gravity[3];
    Scr_GetVector(0, gravity, SCRIPTINSTANCE_SERVER);
    SV_GameSendServerCommand(-1, SV_CMD_RELIABLE,
        va("%c %g %g %g", '2', gravity[0], gravity[1], gravity[2]));
}

static void GScr_SetHeliHeightPatchEnabled_SP()
{
    const unsigned __int16 targetname = Scr_GetConstString(0, SCRIPTINSTANCE_SERVER);
    const int enabled = Scr_GetInt(1, SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < num_heli_height_lock_patches; ++i)
    {
        if (heli_height_lock_patches[i].targetname == targetname)
            heli_height_lock_patches[i].enabled = enabled;
    }
}

static void __cdecl GScr_StopUseAnimTree_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (G_GetEntAnimTree(ent) != ent->pAnimTree)
        Scr_Error(va("cannot change the animtree of classname '%s'",
            SL_ConvertToString(ent->classname, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
    G_SetAnimTree(ent, nullptr);
}

static void GScr_GetDepthOfField_NearStart(scr_entref_t entref)
{
    Scr_AddFloat(GetPlayerEntity(entref)->client->ps.dofNearStart, SCRIPTINSTANCE_SERVER);
}

static void GScr_GetDepthOfField_NearEnd(scr_entref_t entref)
{
    Scr_AddFloat(GetPlayerEntity(entref)->client->ps.dofNearEnd, SCRIPTINSTANCE_SERVER);
}

static void GScr_GetDepthOfField_FarStart(scr_entref_t entref)
{
    Scr_AddFloat(GetPlayerEntity(entref)->client->ps.dofFarStart, SCRIPTINSTANCE_SERVER);
}

static void GScr_GetDepthOfField_FarEnd(scr_entref_t entref)
{
    Scr_AddFloat(GetPlayerEntity(entref)->client->ps.dofFarEnd, SCRIPTINSTANCE_SERVER);
}

static void GScr_GetDepthOfField_NearBlur(scr_entref_t entref)
{
    Scr_AddFloat(GetPlayerEntity(entref)->client->ps.dofNearBlur, SCRIPTINSTANCE_SERVER);
}

static void GScr_GetDepthOfField_FarBlur(scr_entref_t entref)
{
    Scr_AddFloat(GetPlayerEntity(entref)->client->ps.dofFarBlur, SCRIPTINSTANCE_SERVER);
}

static void __cdecl ActorCmd_SPStub_updateprone(scr_entref_t ref)
{
    actor_s *actor = Actor_TurretFromRef_SP(ref);
    if (!BG_ActorIsProne(&actor->ProneInfo, level.time))
        return;
    XAnimTree_s *tree = G_GetActorAnimTree(actor);
    const unsigned int left = Scr_GetAnim(0, tree, SCRIPTINSTANCE_SERVER).index;
    const unsigned int right = Scr_GetAnim(1, tree, SCRIPTINSTANCE_SERVER).index;
    const float weight = static_cast<float>(Scr_GetFloat(2, SCRIPTINSTANCE_SERVER));
    const float goalTime = static_cast<float>(Scr_GetFloat(3, SCRIPTINSTANCE_SERVER));
    const float rate = static_cast<float>(Scr_GetFloat(4, SCRIPTINSTANCE_SERVER));
    DObj *obj = Com_GetServerDObj(actor->ent->s.number);
    G_ActorProneAnimGoal_SP(actor, obj, tree, left, weight, goalTime, rate, true);
    G_ActorProneAnimGoal_SP(actor, obj, tree, right, weight, goalTime, rate, true);
    G_UpdateActorProne_SP(actor, false);
}

static void __cdecl GScr_GetItemArray_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER))
        Scr_Error("cannot call getitemarray with parameters", SCRIPTINSTANCE_SERVER);

    Scr_MakeArray(SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < level.num_entities; ++i)
    {
        gentity_s *ent = &level.gentities[i];
        if (!ent->r.inuse || ent->s.eType != ET_ITEM)
            continue;
        Scr_AddEntity(ent, SCRIPTINSTANCE_SERVER);
        Scr_AddArray(SCRIPTINSTANCE_SERVER);
    }
}

static void PlayerCmd_SetViewLockEnt_SP(scr_entref_t entref)
{
    if (entref.classnum)
        Scr_ObjectError("not an entity", SCRIPTINSTANCE_SERVER);
    else
    {
        iassert(entref.entnum < MAX_GENTITIES);
        if (!g_entities[entref.entnum].client)
            Scr_ObjectError(va("entity %i is not a player", entref.entnum), SCRIPTINSTANCE_SERVER);
    }
    Dvar_SetInt((dvar_s *)player_viewLockEnt, Scr_GetEntity(0)->s.number);
}

static void __cdecl GScr_EnableClientLinkTo_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    ent->r.svFlags &= ~0x200u;
}

static void PlayerCmd_ClearViewLockEnt_SP(scr_entref_t entref)
{
    if (entref.classnum)
        Scr_ObjectError("not an entity", SCRIPTINSTANCE_SERVER);
    else
    {
        iassert(entref.entnum < MAX_GENTITIES);
        if (!g_entities[entref.entnum].client)
            Scr_ObjectError(va("entity %i is not a player", entref.entnum), SCRIPTINSTANCE_SERVER);
    }
    Dvar_SetInt((dvar_s *)player_viewLockEnt, 0);
}

static void GScr_GetNodeOwner_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1)
    {
        Scr_Error("illegal call to getnodeowner()", SCRIPTINSTANCE_SERVER);
        return;
    }
    pathnode_t *node = Scr_GetPathnode(0, SCRIPTINSTANCE_SERVER);
    if (node->dynamic.pOwner.isDefined())
        Scr_AddEntity(node->dynamic.pOwner.sentient()->ent, SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_AngleLerp_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 3)
        Scr_Error("AngleLerp requires 3 parameters", SCRIPTINSTANCE_SERVER);

    const float from = static_cast<float>(Scr_GetFloat(0, SCRIPTINSTANCE_SERVER));
    const float to = static_cast<float>(Scr_GetFloat(1, SCRIPTINSTANCE_SERVER));
    const float lerp = static_cast<float>(Scr_GetFloat(2, SCRIPTINSTANCE_SERVER));
    volatile float delta = to - from;
    volatile float turns = delta * 0.0027777778450399637f;
    volatile float shifted = turns + 0.5f;
    const float signedMagic = std::copysign(8388608.0f, shifted);
    volatile float roundedSum = shifted + signedMagic;
    volatile float rounded = roundedSum - signedMagic;
    volatile float difference = rounded - shifted;
    if (!(difference <= std::copysign(0.0f, shifted)))
        rounded = rounded - 1.0f;
    volatile float fraction = turns - rounded;
    volatile float scaled = fraction * lerp;
    volatile float degrees = scaled * 360.0f;
    volatile float result = degrees + from;
    Scr_AddFloat(result, SCRIPTINSTANCE_SERVER);
}

static void PlayerCmd_sprintButtonPressed_SP(scr_entref_t entref)
{
    gentity_s *ent;
    if (entref.classnum)
    {
        Scr_ObjectError("not an entity", SCRIPTINSTANCE_SERVER);
        ent = 0;
    }
    else
    {
        ent = &g_entities[entref.entnum];
        if (!ent->client)
            Scr_ObjectError(va("entity %i is not a player", entref.entnum), SCRIPTINSTANCE_SERVER);
    }
    Scr_AddInt(ent->client->button_bitsSinceLastFrame.testBit(1)
        || ent->client->button_bits.testBit(1), SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_SetLocalWindSource_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    const int enabled = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    G_AddEvent(ent, EV_SETLOCALWIND, enabled);
}

static void GScr_GetCycleOriginOffset_SP()
{
    float angles[3];
    float axis[3][3];
    float rotation[2];
    float start[3];
    float end[3];
    float delta[3];
    float result[3];

    Scr_GetVector(0, angles, SCRIPTINSTANCE_SERVER);
    const scr_anim_s anim = Scr_GetAnim(1, 0, SCRIPTINSTANCE_SERVER);
    AnglesToAxis(angles, axis);
    const XAnim_s *anims = Scr_GetAnims(anim.tree, SCRIPTINSTANCE_SERVER);
    XAnimGetAbsDelta(anims, anim.index, rotation, start, 0.0f);
    XAnimGetAbsDelta(anims, anim.index, rotation, end, 1.0f);
    Vec3Sub(end, start, delta);
    result[0] = (axis[2][0] * delta[2] + axis[0][0] * delta[0]) + axis[1][0] * delta[1];
    result[1] = (axis[2][1] * delta[2] + axis[0][1] * delta[0]) + axis[1][1] * delta[1];
    result[2] = (axis[2][2] * delta[2] + axis[1][2] * delta[1]) + axis[0][2] * delta[0];
    Scr_AddVector(result, SCRIPTINSTANCE_SERVER);
}

static void __cdecl ActorCmd_SetTurretAnim_SP(scr_entref_t ref)
{
    actor_s *self = Actor_TurretFromRef_SP(ref);
    const scr_anim_s anim = Scr_GetAnim(0, G_GetActorAnimTree(self), SCRIPTINSTANCE_SERVER);
    Actor_SP_Ext(self)->turretAnimIndex = static_cast<unsigned short>(anim.index);
    Actor_SP_Ext(self)->hasTurretAnim = true;
}

static void ActorCmd_PickupGrenade_SP(scr_entref_t entref)
{
    actor_s *self = entref.classnum ? NULL : g_entities[entref.entnum].actor;
    if ( !self )
    {
        Scr_ObjectError("not an actor", SCRIPTINSTANCE_SERVER);
        return;
    }
    if ( self->pGrenade.isDefined() )
        Actor_Grenade_Pickup_SP(self);
}

static void GScr_WeaponMaxGibDistance_SP()
{
    char *name = Scr_GetString(0, SCRIPTINSTANCE_SERVER);
    unsigned int weapon = G_GetWeaponIndexForName(name);
    Scr_VerifyWeaponIndex(weapon, name);
    Scr_AddFloat(BG_GetWeaponDef(weapon)->maxGibDistance, SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_BadPlaceDelete_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1)
    {
        Scr_Error("Incorrect number of parameters\n", SCRIPTINSTANCE_SERVER);
        return;
    }
    if (!*Scr_GetString(0, SCRIPTINSTANCE_SERVER))
    {
        Scr_Error("badplace_delete called with name \"\"", SCRIPTINSTANCE_SERVER);
        return;
    }
    Path_FreeBadPlace(Path_FindBadPlace(Scr_GetConstString(0, SCRIPTINSTANCE_SERVER)));
    Actor_BadPlace_UpdateFleeingActors();
}

static void __cdecl PlayerCmd_SetPlayerViewRateScale_SP(scr_entref_t)
{
    Dvar_SetFloat((dvar_s *)player_viewRateScale, Scr_GetFloat(0, SCRIPTINSTANCE_SERVER));
}

static void __cdecl PlayerCmd_ResetPlayerViewRateScale_SP(scr_entref_t)
{
    Dvar_SetFloat((dvar_s *)player_viewRateScale, 0.0f);
}

static void __cdecl Rope_GetPosition(int rope_index, float fraction, float *position)
{
    iassert(Rope_IsValid(rope_index));
    rope_t *rope = &g_ropes[rope_index];
    if (rope->m_num_particles)
    {
        g_ropeCurve.Reinit();
        for (int i = 0; i < rope->m_num_particles; ++i)
            g_ropeCurve.AddNode(rope->m_particles[i].p);
        g_ropeCurve.mCurveType = cCurve::CURVE_BSPLINE;
        g_ropeCurve.Build();
        g_ropeCurve.GetPos(fraction, position);
    }
}

static void __cdecl Scr_RopeGetPosition_SP()
{
    if (onlinegame->current.enabled)
        Scr_Error("ropegetposition doesnt support online games.", SCRIPTINSTANCE_SERVER);
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 2)
        Scr_Error("Incorrect number of parameters", SCRIPTINSTANCE_SERVER);
    int rope_index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    float fraction = Scr_GetFloat(1, SCRIPTINSTANCE_SERVER);
    if (fraction < 0.0f || fraction > 1.0f)
        Scr_Error("The fraction must be between 0 and 1", SCRIPTINSTANCE_SERVER);
    float position[3];
    Rope_GetPosition(rope_index, fraction, position);
    Scr_AddVector(position, SCRIPTINSTANCE_SERVER);
}

static void GScr_IsPlayerReloading_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client)
    {
        Scr_Error("isplayerreloading should only be called for players.", SCRIPTINSTANCE_SERVER);
        return;
    }
    const int state = ent->client->ps.weaponstate;
    Scr_AddInt(state >= WEAPON_RELOADING && state <= WEAPON_RELOAD_QUICK_EMPTY,
        SCRIPTINSTANCE_SERVER);
}

static void PlayerCmd_DisableTurretDismount_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ObjectError(va("entity %i is not a player", entref.entnum), SCRIPTINSTANCE_SERVER);
    ent->client->ps.weapFlags |= 0x800000u;
}

static void CMD_VEH_SetHealthPercent(scr_entref_t entref)
{
    gentity_s *ent = GScr_GetVehicle(entref);
    if (!Scr_GetNumParam(SCRIPTINSTANCE_SERVER))
        Scr_Error("Insufficient arguments for setHealthPercent", SCRIPTINSTANCE_SERVER);
    const double scaled = Scr_GetFloat(0, SCRIPTINSTANCE_SERVER) * 15.0;
    const int value = scaled >= -2147483648.0 && scaled < 2147483648.0
        ? static_cast<int>(scaled) : (-2147483647 - 1);
    ent->s.time2 = value & 0xF;
}

static void GScr_SetWaterBrush_SP()
{
    if ( Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1 )
        return;

    gentity_s *ent = Scr_GetEntity(0);
    Dvar_SetInt(const_cast<dvar_s *>(waterbrush_entity), ent->s.number);
}

static void GScr_SetCollectible_SP()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    char value[50];
    const dvar_s *bg_collectibles = _Dvar_RegisterString("bg_collectibles", "0000000000000000000000000000000000000000000000000", 1, "");
    I_strncpyz(value, bg_collectibles->current.string, sizeof(value));
    if (index < 1 || index > (int)strlen(value))
        return;
    value[index - 1] = '1';
    Dvar_SetString((dvar_s *)bg_collectibles, value);
    Cbuf_InsertText(0, "updategamerprofile\n");
}

static void __cdecl ActorCmd_CheckCoverExitPosWithPath_SP(scr_entref_t ref)
{
    actor_s *self = Actor_TurretFromRef_SP(ref);
    float exitPos[3];
    Scr_GetVector(0, exitPos, SCRIPTINSTANCE_SERVER);
    Scr_AddInt(Actor_CheckCoverExitPosWithPath_SP(self, exitPos), SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_HasPath_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->actor)
    {
        Scr_Error(va("haspath must be called on an AI, not on a '%s'",
            SL_ConvertToString(ent->classname, SCRIPTINSTANCE_SERVER)), SCRIPTINSTANCE_SERVER);
        return;
    }
    Scr_AddInt(Actor_HasPath(ent->actor), SCRIPTINSTANCE_SERVER);
}

static int __cdecl G_CanSpawnTurret()
{
    for (int i = 0; i < 32; ++i)
    {
        if (!turretInfoStore[i].inuse)
            return 1;
    }
    return 0;
}

static void __cdecl GScr_CanSpawnTurret_SP()
{
    Scr_AddInt(G_CanSpawnTurret(), SCRIPTINSTANCE_SERVER);
}

static void GScr_WeaponDoGibbing_SP()
{
    char *name = Scr_GetString(0, SCRIPTINSTANCE_SERVER);
    unsigned int weapon = G_GetWeaponIndexForName(name);
    Scr_VerifyWeaponIndex(weapon, name);
    Scr_AddInt(BG_GetWeaponDef(weapon)->doGibbing, SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_ThreatBiasGroupExists_SP()
{
    if ( Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1 )
        Scr_ParamError(0, "threatbiasgroupexists [name]", SCRIPTINSTANCE_SERVER);

    const unsigned __int16 groupName = Scr_GetConstString(0, SCRIPTINSTANCE_SERVER);
    Scr_AddInt(GScr_GetThreatBiasGroupIndex_SP(groupName) >= 0, SCRIPTINSTANCE_SERVER);
}

static void GScr_GetMapSunDirection_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER))
        Scr_Error("Incorrect number of parameters\n", SCRIPTINSTANCE_SERVER);
    Scr_AddVector(g_spMapSunDirection, SCRIPTINSTANCE_SERVER);
}

static void GScr_NormalizeSunDirection_SP(float *direction)
{
    float length = std::sqrt((direction[0] * direction[0] + direction[1] * direction[1])
        + direction[2] * direction[2]);
    if (-length >= 0.0f)
        length = 1.0f;
    const float scale = 1.0f / length;
    for (int i = 0; i < 3; ++i)
        direction[i] *= scale;
}

static void GScr_SetSunDirection_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 1)
        Scr_Error("Incorrect number of parameters\n", SCRIPTINSTANCE_SERVER);
    float direction[3];
    Scr_GetVector(0, direction, SCRIPTINSTANCE_SERVER);
    GScr_NormalizeSunDirection_SP(direction);
    SV_SetConfigstring(CS_SUNDIR, va("%g %g %g", direction[0], direction[1], direction[2]));
}

static void __cdecl Scr_RopeAddWorldAnchor_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) != 3)
        Scr_Error("Incorrect number of parameters", SCRIPTINSTANCE_SERVER);
    int rope_index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    float fraction = Scr_GetFloat(1, SCRIPTINSTANCE_SERVER);
    if (fraction < 0.0f || fraction > 1.0f)
        Scr_Error("The fraction must be between 0 and 1", SCRIPTINSTANCE_SERVER);
    float position[3];
    Scr_GetVector(2, position, SCRIPTINSTANCE_SERVER);
    SV_GameSendServerCommand(-1, SV_CMD_RELIABLE,
        va("%c %d %d %1.1f, %d, %1.1f, %1.1f, %1.1f", 0x23, 0x55, rope_index,
            fraction, -1, position[0], position[1], position[2]));
}

static void GScr_StopUsingTurret_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client || (ent->client->ps.eFlags & 0x300) == 0)
        return;
    gentity_s *turret = &g_entities[ent->client->ps.viewlocked_entNum];
    if (turret->s.eType == ET_MG42)
        G_ClientStopUsingTurret(turret);
}

static int GScr_BadPlaceDuration_SP(double seconds)
{
    volatile float milliseconds = seconds * 1000.0f;
    const double rounded = std::nearbyint(static_cast<double>(milliseconds) + 0.4999999990686774);
    if (!(rounded >= -2147483648.0 && rounded < 2147483648.0))
        return INT_MIN;
    return static_cast<int>(rounded);
}

static int GScr_BadPlaceTeams_SP(unsigned int first, const char *functionName)
{
    int teams = 0;
    for (unsigned int i = first; i < Scr_GetNumParam(SCRIPTINSTANCE_SERVER); ++i)
    {
        const char *team = Scr_GetString(i, SCRIPTINSTANCE_SERVER);
        if (!I_stricmp(team, "axis")) teams |= 2;
        else if (!I_stricmp(team, "allies")) teams |= 4;
        else if (!I_stricmp(team, "neutral")) teams |= 8;
        else if (!I_stricmp(team, "all")) teams |= 14;
        else Scr_Error(va("unknown team '%s' in %s (should be axis, allies, or neutral)", team, functionName), SCRIPTINSTANCE_SERVER);
    }
    return teams;
}

static void Path_MakeBadPlaceBrush_SP(unsigned int name, int duration, int teamflags, gentity_s *volume)
{
    badplace_parms_t parms;
    volume->flags |= 0x200000u;
    parms.brush.volume = volume;
    parms.brush.radius = static_cast<float>(RadiusFromBounds2D(volume->r.mins, volume->r.maxs));
    if (ai_enableBadPlaces->current.enabled)
    {
        Path_MakeBadPlaceEx(name, duration, teamflags, 2, &parms);
        Actor_BadPlacesChanged();
    }
}

static void GScr_BadPlaceBrush_SP()
{
    if (Scr_GetNumParam(SCRIPTINSTANCE_SERVER) < 3)
    {
        Scr_Error("Incorrect badplace_cylinder() call.\n", SCRIPTINSTANCE_SERVER);
        return;
    }
    const char *nameText = Scr_GetString(0, SCRIPTINSTANCE_SERVER);
    const unsigned int name = *nameText ? Scr_GetConstString(0, SCRIPTINSTANCE_SERVER) : 0;
    const int duration = GScr_BadPlaceDuration_SP(Scr_GetFloat(1, SCRIPTINSTANCE_SERVER));
    gentity_s *volume = Scr_GetEntity(2);
    const int teams = GScr_BadPlaceTeams_SP(3, "badplace_brush");
    Path_MakeBadPlaceBrush_SP(name, duration, teams ? teams : 14, volume);
}

static void __cdecl GScr_ResetAILimit_SP()
{
    g_spActorLimit = 32;
}

static void GScr_AbsAngleClamp360_SP()
{
    const float angle = static_cast<float>(Scr_GetFloat(0, SCRIPTINSTANCE_SERVER));
    const float normalized = static_cast<float>(AngleNormalize360(angle));
    Scr_AddFloat(normalized, SCRIPTINSTANCE_SERVER);
}

static void PlayerCmd_gasButtonPressed(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (!ent->client)
        Scr_ObjectError(va("entity %i is not a player", entref.entnum), SCRIPTINSTANCE_SERVER);
    Scr_AddInt(ent->client->button_bitsSinceLastFrame.testBit(19)
        || ent->client->button_bits.testBit(19), SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_ToggleIK_SP(scr_entref_t entref)
{
    gentity_s *ent = 0;
    if ( entref.classnum )
        Scr_ObjectError("not an entity", SCRIPTINSTANCE_SERVER);
    else
        ent = &g_entities[entref.entnum];

    if ( Scr_GetInt(0, SCRIPTINSTANCE_SERVER) )
        ent->flags &= ~0x10000000;
    else
        ent->flags |= 0x10000000;
    Scr_AddInt(1, SCRIPTINSTANCE_SERVER);
}

static void GScr_WorldToLocalCoords_SP(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    float world[3];
    float transform[4][3];
    float local[3];
    Scr_GetVector(0, world, SCRIPTINSTANCE_SERVER);
    AnglesToAxis(ent->r.currentAngles, transform);
    Vec3Copy(ent->r.currentOrigin, transform[3]);
    MatrixTransposeTransformVector43(world, transform, local);
    Scr_AddVector(local, SCRIPTINSTANCE_SERVER);
}

static void __cdecl GScr_MakeLocalizedString_SP()
{
    char message[1024];
    char localized[1024];
    Scr_ConstructMessageString(0, Scr_GetNumParam(SCRIPTINSTANCE_SERVER) - 1,
        "Script localized string", message, sizeof(message));
    SEH_LocalizeTextMessageWithBindings(0, message, "Script localized string", localized, sizeof(localized));
    Scr_AddString(localized, SCRIPTINSTANCE_SERVER);
}

static void Scr_Objective_Ring_SP()
{
    const int index = Scr_GetInt(0, SCRIPTINSTANCE_SERVER);
    if (static_cast<unsigned int>(index) >= 32)
        Scr_Error(va("index %i is an illegal objective index. Valid indexes are 0 to %i\n", index, 31), SCRIPTINSTANCE_SERVER);
    char config[1024];
    Objective_Get(index, config, sizeof(config));
    const char *value = Info_ValueForKey(config, "ring");
    const int ring = value[0] ? atoi(value) : 0;
    Info_SetValueForKey(config, "ring", va("%i", ring == 0));
    Objective_Put(index, config);
}

// The sun's own color for people, guns and doors (SP: configstring CS_SUNLIGHT, read by the picture)
float g_spSunLight[6]; bool g_spSunLightOn; SpFog g_spFog;
static void __cdecl SP_SetSunLight()
{
    const int count = Scr_GetNumParam(SCRIPTINSTANCE_SERVER);
    if (count != 3 && count != 6)
        Scr_Error("Incorrect number of parameters\n", SCRIPTINSTANCE_SERVER);
    for (int i = 0; i < 6; ++i)
        g_spSunLight[i] = Scr_GetFloat(count == 6 ? i : i % 3, SCRIPTINSTANCE_SERVER);
    g_spSunLightOn = true;
}
static void __cdecl SP_ResetSunLight() { g_spSunLightOn = false; }

// Checkpoints in two steps: a script saves, looks whether the player lives through the next seconds, and only then
// makes that save the one to come back to.
static void Checkpoint_Save(bool commit)
{
    char filename[64];
    const char *name = Scr_GetString(0, SCRIPTINSTANCE_SERVER);
    Com_sprintf(filename, sizeof(filename), "%s-%s", Dvar_GetString("mapname"), name[0] ? name : "auto");
    const int result = G_SP_SaveGame(filename, "", "$default", 0, commit ? 2 : 0, true, 0, nullptr, 0);
    printf("VITA campaign: checkpoint %s%s (%d)\n", filename, commit ? "" : ", not final yet", result);
    Scr_AddInt(result, SCRIPTINSTANCE_SERVER);
}
static void __cdecl SP_SaveGameNoCommit() { Checkpoint_Save(false); }
static void __cdecl SP_CommitSave() { printf("VITA campaign: the last checkpoint is final (%d)\n", G_SP_CommitCheckpoint(Scr_GetInt(0, SCRIPTINSTANCE_SERVER))); }
static void __cdecl SP_IsSaveSuccessful() { Scr_AddInt(G_SP_CheckpointGood(), SCRIPTINSTANCE_SERVER); }

// The same names exist for multiplayer, but the campaign's program answers differently.
static void __cdecl SP_GScr_SetTimeScale()
{
    const int maxClients = com_maxclients->current.integer;
    int connected = 0;
    for (int client = 0; client < maxClients; ++client)
        if (svs.clients[client].header.state > CS_ZOMBIE)
            ++connected;
    if (connected <= 1)
        Dvar_SetFloat(const_cast<dvar_t *>(com_timescale), Scr_GetFloat(0, SCRIPTINSTANCE_SERVER));
}

static void __cdecl SP_GScr_ShellShock(scr_entref_t entref)
{
    gentity_s *ent = GetPlayerEntity(entref);
    if ((unsigned int)Scr_GetNumParam(SCRIPTINSTANCE_SERVER) < 2)
        Scr_Error("USAGE: <player> shellshock(<shellshockname>, <duration>)\n", SCRIPTINSTANCE_SERVER);

    char *shock = Scr_GetString(0, SCRIPTINSTANCE_SERVER);
    const float milliseconds = Scr_GetFloat(1, SCRIPTINSTANCE_SERVER) * 1000.0f;
    const double rounded = std::nearbyint((double)milliseconds + 9.313225746154785e-10);
    const int duration = rounded >= -2147483648.0 && rounded < 2147483648.0
        ? (int)rounded : INT_MIN;
    if (duration < 0 || duration > 60000)
        Scr_ParamError(1, va("duration %g should be >= 0 and <= 60",
            (float)duration * 0.001f), SCRIPTINSTANCE_SERVER);

    const playerState_s *ps = &ent->client->ps;
    if (ps->shellshockDuration > duration
        && ps->shellshockDuration > (int)(
            (unsigned int)level.time - (unsigned int)ps->shellshockTime))
        return;

    char configstring[1024];
    for (int id = 1; id < 16; ++id)
    {
        SV_GetConfigstring(CS_SHELLSHOCKS + id, configstring, sizeof(configstring));
        if (!I_stricmp(configstring, shock))
        {
            ent->client->ps.shellshockIndex = id;
            ent->client->ps.shellshockTime = level.time;
            ent->client->ps.shellshockDuration = duration;
            ent->client->ps.pm_flags |= 0x10000u;
            return;
        }
    }
    Scr_Error(va("shellshock '%s' was not precached\n", shock), SCRIPTINSTANCE_SERVER);
}

static void __cdecl SP_ScrCmd_GetOrigin(scr_entref_t entref)
{
    float origin[3]; // [esp+4h] [ebp-10h] BYREF
    gentity_s *ent; // [esp+10h] [ebp-4h]

    ent = GetEntity(entref);
    if ( ent->r.bmodel )
        G_EntityCentroid(ent, origin);
    else
    {
        origin[0] = ent->r.currentOrigin[0];
        origin[1] = ent->r.currentOrigin[1];
        origin[2] = ent->r.currentOrigin[2];
    }
    Scr_AddVector(origin, SCRIPTINSTANCE_SERVER);
}

static void __cdecl SP_GScr_GetTagAngles(scr_entref_t entref)
{
    VariableUnion tagName; // [esp+0h] [ebp-14h]
    float angles[3]; // [esp+4h] [ebp-10h] BYREF
    gentity_s *ent; // [esp+10h] [ebp-4h]

    ent = GetEntity(entref);
    tagName.intValue = Scr_GetConstLowercaseString(0, SCRIPTINSTANCE_SERVER);
    if (!GScr_UpdateTagInternal(ent, tagName.stringValue, &level.cachedTagMat, 0))
        return;
    AxisToAngles(level.cachedTagMat.tagMat, angles);
    Scr_AddVector(angles, SCRIPTINSTANCE_SERVER);
}

static void __cdecl SP_GScr_GetTagOrigin(scr_entref_t entref)
{
    VariableUnion tagName; // [esp+0h] [ebp-8h]
    gentity_s *ent; // [esp+4h] [ebp-4h]

    ent = GetEntity(entref);
    tagName.intValue = Scr_GetConstLowercaseString(0, SCRIPTINSTANCE_SERVER);
    if (!GScr_UpdateTagInternal(ent, tagName.stringValue, &level.cachedTagMat, 0))
        return;
    Scr_AddVector(level.cachedTagMat.tagMat[3], SCRIPTINSTANCE_SERVER);
}

static void __cdecl SP_GScr_DisableAimAssist(scr_entref_t entref)
{
    gentity_s *ent; // [esp+8h] [ebp-4h]

    ent = GetEntity(entref);
    ent->s.lerp.eFlags &= ~0x800u;
}

static void __cdecl SP_GScr_EnableAimAssist(scr_entref_t entref)
{
    gentity_s *ent; // [esp+8h] [ebp-4h]

    ent = GetEntity(entref);
    ent->s.lerp.eFlags |= 0x800u;
}

static void __cdecl SP_GScr_UseTriggerRequireLookAt(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    if (ent->classname != scr_const.trigger_use
        && ent->classname != scr_const.trigger_radius_use)
    {
        Scr_Error("The UseTriggerRequireLookAt command only works on trigger_use and trigger_radius_use entities.\n", SCRIPTINSTANCE_SERVER);
    }
    ent->trigger.requireLookAt = true;
}

static void __cdecl SP_ScrCmd_UseBy(scr_entref_t entref)
{
    gentity_s *ent = GetEntity(entref);
    gentity_s *other = Scr_GetEntity(0);
    if (other->active && other->client && other->client->ps.viewlocked_entNum == ent->s.number)
    { // SP 0x007F43A0: "use" on the gun a player is at makes them leave it
        other->active = (other->client->ps.eFlags & 0x300) != 0 ? 2 : 0;
        return;
    }
    Scr_AddEntity(other, SCRIPTINSTANCE_SERVER);
    Scr_Notify(ent, scr_const.trigger, 1u);
    if (void (__cdecl *use)(gentity_s *, gentity_s *, gentity_s *) = entityHandlers[ent->handler].use)
    {
        g_spScriptUse = true;
        use(ent, other, other);
        g_spScriptUse = false;
    }
}

// SP 0x007F4080: which way is north on the map in the corner.
static void __cdecl SP_SetNorthYaw()
{
    char *yaw = (char *)Scr_GetString(0, SCRIPTINSTANCE_SERVER); SV_SetConfigstring(CS_NORTHYAW, yaw);
    const float a = (float)atof(yaw) * 0.0174533f; level.compassNorth[0] = cosf(a); level.compassNorth[1] = sinf(a);
}
// SP 0x007FAC20, 0x007FAC90: a mounted gun that may not fire.
static void __cdecl SP_TurretFire(scr_entref_t entref, bool on)
{
    gentity_s *ent = GetEntity(entref); if (!ent->pTurretInfo) { Scr_Error(SCRIPTINSTANCE_SERVER, "entity is not a turret", false); return; }
    if (on) ent->pTurretInfo->flags &= ~0x4000; else ent->pTurretInfo->flags |= 0x4000;
}
static void __cdecl SP_TurretFireDisable(scr_entref_t entref) { SP_TurretFire(entref, false); }
static void __cdecl SP_TurretFireEnable(scr_entref_t entref) { SP_TurretFire(entref, true); }
// SP 0x007FE730, 0x007FE640: events 0xC8 and 0xC5 tell the player's side how a body or a piece of wood floats; nothing floats there yet.
static void __cdecl SP_ScaleBuoyancy(scr_entref_t) { Scr_GetFloat(0, SCRIPTINSTANCE_SERVER); }
static void __cdecl SP_FloatLonger(scr_entref_t) {}

const BuiltinFunctionDef g_sp_campaign_functions[] =
{
    { "setnorthyaw", SP_SetNorthYaw, 0 },
    { "setsunlight", SP_SetSunLight, 0 },
    { "resetsunlight", SP_ResetSunLight, 0 },
    { "savegamenocommit", SP_SaveGameNoCommit, 0 },
    { "commitsave", SP_CommitSave, 0 },
    { "issavesuccessful", SP_IsSaveSuccessful, 0 },
    { "setvehiclenodeenabled", GScr_SetVehicleNodeEnabled, 0 },
    { "settimescale", SP_GScr_SetTimeScale, 0 },
    { "objective_add", SP_Scr_Objective_Add, 0 },
    { "objective_team", SP_GScr_Objective_Team, 0 },
    { "objective_delete", SP_Scr_Objective_Delete, 0 },
    { "objective_state", SP_Scr_Objective_State, 0 },
    { "objective_position", SP_Scr_Objective_Position, 0 },
    { "objective_current", SP_Scr_Objective_Current, 0 },
    { "objective_icon", SP_Scr_Objective_Icon, 0 },
    { "objective_set3d", Scr_Objective_Set3D_SP, 0 },
    { "objective_string", Scr_Objective_String_SP, 0 },
    { "bullettracer", GScr_BulletTracer_SP, 0 },
    { "setcellvisibleatpos", GScr_SetCellVisibleAtPos_SP, 0 },
    { "objective_additionalposition", Scr_Objective_AdditionalPosition_SP, 0 },
    { "setcellinvisibleatpos", GScr_SetCellInvisibleAtPos_SP, 0 },
    { "createrope", Scr_CreateRope_SP, 0 },
    { "roperemoveanchor", Scr_RopeRemoveAnchor_SP, 0 },
    { "setenablenode", Scr_SetEnableNode, 0 },
    { "ropeaddentityanchor", Scr_RopeAddEntityAnchor_SP, 0 },
    { "gettimescale", GScr_GetTimeScale_SP, 0 },
    { "objective_additionalcurrent", Scr_Objective_AdditionalCurrent_SP, 0 },
    { "ropesetparam", Scr_RopeSetParam_SP, 0 },
    { "setignoremegroup", GScr_SetIgnoreMeGroup_SP, 0 },
    { "getspawnerteamarray", GScr_GetSpawnerTeamArray_SP, 0 },
    { "setphysicsgravitydir", GScr_SetPhysicsGravityDir_SP, 0 },
    { "setheliheightpatchenabled", GScr_SetHeliHeightPatchEnabled_SP, 0 },
    { "getitemarray", GScr_GetItemArray_SP, 0 },
    { "getnodeowner", GScr_GetNodeOwner_SP, 0 },
    { "anglelerp", GScr_AngleLerp_SP, 0 },
    { "getcycleoriginoffset", GScr_GetCycleOriginOffset_SP, 0 },
    { "weaponmaxgibdistance", GScr_WeaponMaxGibDistance_SP, 0 },
    { "badplace_delete", GScr_BadPlaceDelete_SP, 0 },
    { "ropegetposition", Scr_RopeGetPosition_SP, 0 },
    { "setwaterbrush", GScr_SetWaterBrush_SP, 0 },
    { "setcollectible", GScr_SetCollectible_SP, 0 },
    { "canspawnturret", GScr_CanSpawnTurret_SP, 0 },
    { "weapondogibbing", GScr_WeaponDoGibbing_SP, 0 },
    { "threatbiasgroupexists", GScr_ThreatBiasGroupExists_SP, 0 },
    { "getmapsundirection", GScr_GetMapSunDirection_SP, 0 },
    { "setsundirection", GScr_SetSunDirection_SP, 0 },
    { "ropeaddworldanchor", Scr_RopeAddWorldAnchor_SP, 0 },
    { "badplace_brush", GScr_BadPlaceBrush_SP, 0 },
    { "resetailimit", GScr_ResetAILimit_SP, 0 },
    { "absangleclamp360", GScr_AbsAngleClamp360_SP, 0 },
    { "makelocalizedstring", GScr_MakeLocalizedString_SP, 0 },
    { "objective_ring", Scr_Objective_Ring_SP, 0 },
    { "recordline", Nothing_F, 0 },
    { "recordent", Nothing_F, 0 },
    { "updategamerprofile", Nothing_F, 0 },
    { "setuinextlevel", Nothing_F, 0 },
    { "prefetchlevel", Nothing_F, 0 },
    { "splitviewallowed", Nothing_F, 0 },
    { "setdebugangles", Nothing_F, 0 },
    { "setdebugorigin", Nothing_F, 0 },
    { nullptr, nullptr, 0 }
};
const unsigned int g_sp_campaign_function_count = ARRAY_COUNT(g_sp_campaign_functions) - 1;
const BuiltinMethodDef g_sp_campaign_methods[] =
{
    { "turretfiredisable", SP_TurretFireDisable, 0 },
    { "turretfireenable", SP_TurretFireEnable, 0 },
    { "scalebuoyancy", SP_ScaleBuoyancy, 0 },
    { "floatlonger", SP_FloatLonger, 0 },
    { "shellshock", SP_GScr_ShellShock, 0 },
    { "getorigin", SP_ScrCmd_GetOrigin, 0 },
    { "gettagangles", SP_GScr_GetTagAngles, 0 },
    { "gettagorigin", SP_GScr_GetTagOrigin, 0 },
    { "disableaimassist", SP_GScr_DisableAimAssist, 0 },
    { "enableaimassist", SP_GScr_EnableAimAssist, 0 },
    { "usetriggerrequirelookat", SP_GScr_UseTriggerRequireLookAt, 0 },
    { "useby", SP_ScrCmd_UseBy, 0 },
    { "itemweaponsetoptions", GScr_ItemWeaponSetOptions_SP, 0 },
    { "isweaponoverheating", GScr_IsWeaponOverheating_SP, 0 },
    { "bypasssledgehammer", GScr_BypassSledgehammer_SP, 0 },
    { "disableclientlinkto", GScr_DisableClientLinkTo_SP, 0 },
    { "shoot", ActorCmd_Shoot_SP, 0 },
    { "playeranimscriptevent", GScr_PlayerAnimScriptEvent_SP, 0 },
    { "setanimratecomplete", GScr_SetAnimRateComplete_SP, 0 },
    { "magicgrenade", GScr_SPMethod_MagicGrenade, 0 },
    { "stopuseanimtree", GScr_StopUseAnimTree_SP, 0 },
    { "getdepthoffield_nearstart", GScr_GetDepthOfField_NearStart, 0 },
    { "getdepthoffield_nearend", GScr_GetDepthOfField_NearEnd, 0 },
    { "getdepthoffield_farstart", GScr_GetDepthOfField_FarStart, 0 },
    { "getdepthoffield_farend", GScr_GetDepthOfField_FarEnd, 0 },
    { "getdepthoffield_nearblur", GScr_GetDepthOfField_NearBlur, 0 },
    { "getdepthoffield_farblur", GScr_GetDepthOfField_FarBlur, 0 },
    { "updateprone", ActorCmd_SPStub_updateprone, 0 },
    { "setviewlockent", PlayerCmd_SetViewLockEnt_SP, 0 },
    { "enableclientlinkto", GScr_EnableClientLinkTo_SP, 0 },
    { "clearviewlockent", PlayerCmd_ClearViewLockEnt_SP, 0 },
    { "sprintbuttonpressed", PlayerCmd_sprintButtonPressed_SP, 0 },
    { "setlocalwindsource", GScr_SetLocalWindSource_SP, 0 },
    { "setturretanim", ActorCmd_SetTurretAnim_SP, 0 },
    { "pickupgrenade", ActorCmd_PickupGrenade_SP, 0 },
    { "setplayerviewratescale", PlayerCmd_SetPlayerViewRateScale_SP, 0 },
    { "resetplayerviewratescale", PlayerCmd_ResetPlayerViewRateScale_SP, 0 },
    { "isplayerreloading", GScr_IsPlayerReloading_SP, 0 },
    { "disableturretdismount", PlayerCmd_DisableTurretDismount_SP, 0 },
    { "sethealthpercent", CMD_VEH_SetHealthPercent, 0 },
    { "checkcoverexitposwithpath", ActorCmd_CheckCoverExitPosWithPath_SP, 0 },
    { "haspath", GScr_HasPath_SP, 0 },
    { "stopusingturret", GScr_StopUsingTurret_SP, 0 },
    { "gasbuttonpressed", PlayerCmd_gasButtonPressed, 0 },
    { "toggleik", GScr_ToggleIK_SP, 0 },
    { "worldtolocalcoords", GScr_WorldToLocalCoords_SP, 0 },
    { "setsoundblend", Nothing_M, 0 },
    { "forcetexturestoload", Nothing_M, 0 },
    { "setlookattext", G_SPSetLookAtText, 0 },
    { nullptr, nullptr, 0 }
};
const unsigned int g_sp_campaign_method_count = ARRAY_COUNT(g_sp_campaign_methods) - 1;

#ifdef __vita__ // mod (vita): the checkpoint
void G_SP_SideCampaign(SideIO io)
{
    extern int g_entsWithRopesCount;
    io(g_spObjective, sizeof(g_spObjective), SIDE_RAW); io(g_spCellsOff, sizeof(g_spCellsOff), SIDE_RAW); io(g_entsWithRopes, sizeof(g_entsWithRopes), SIDE_RAW); io(&g_entsWithRopesCount, 4, SIDE_RAW);
    io(g_spLookAtText, sizeof(g_spLookAtText), SIDE_STRINGS); io(g_spSunLight, sizeof(g_spSunLight), SIDE_RAW); io(&g_spSunLightOn, sizeof(g_spSunLightOn), SIDE_RAW);
    unsigned int serial = g_spFog.serial; io(&g_spFog, sizeof(g_spFog), SIDE_RAW); if (g_spRestoring) { g_spFog.serial = (serial > g_spFog.serial ? serial : g_spFog.serial) + 1; g_spFog.seconds = 0; for (unsigned int &s : g_spObjectiveSerial) ++s; } // the picture and the display look again
}
#endif
