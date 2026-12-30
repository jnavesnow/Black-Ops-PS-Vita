// vita/mission.cpp: what the campaign has and the other modes have not, as far as the picture goes: fog and sun the scripts change on the way.
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_sp/g_sp_campaign.h>
#include <qcommon/common.h>
#include <clientscript/cscr_stringlist.h>
#include <server_mp/sv_init_mp.h>
#include <universal/com_math_anglevectors.h>
#include "scene.h"
#include "gfx.h"
#include <psp2/kernel/sysmem.h>
void *vita_save_room(int bytes) { void *at = nullptr; const SceUID b = sceKernelAllocMemBlock("checkpoint", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (bytes + 0xfff) & ~0xfff, nullptr); return b >= 0 && sceKernelGetMemBlockBase(b, &at) >= 0 ? at : nullptr; } // a mission's checkpoint: two of them
static bool num(const char *name, float *v, int n) { const dvar_s *d = Dvar_FindVar(name); if (!d) return false; if (n == 1) v[0] = d->type == DVAR_TYPE_INT ? d->current.integer : d->current.value; else memcpy(v, d->current.vector, n * 4); return true; }
static float s_sunAt[2]; // the map's own angles
void vita_mission_begin(void) // with the engine's own settings, before the first script: what the picture's settings say of the map's sun (R_CopyParseParamsToDvars); scripts read them and set them
{
    _Dvar_RegisterFloat("aim_view_sensitivity_override", -1, -1, 5, 0x1000, "override value for view sensitivity"); for (const char *n : { "cg_hideWeaponHeat", "cg_drawWeaponHeatVertical" }) _Dvar_RegisterBool(n, 0, 0x1000, ""); // scripts set them; the PC only registers the last two, too
    float own[4], at[2]; if (!gfxSun(own, at)) return; _Dvar_RegisterFloat("r_lightTweakSunLight", own[3], 0, 32, 0x1200, "Sunlight strength"); _Dvar_RegisterVec3("r_lightTweakSunDirection", at[0], at[1], 0, -360, 360, 0x1200, "Sun direction"); memcpy(s_sunAt, at, sizeof at);
}
bool vita_tied(const playerState_s &ps) { return com_spCampaign && ps.pm_type == 1; } // PlayerLinkTo, PlayerLinkToDelta, PlayerLinkToAbsolute: the eye rides on a joint of the body the script put there
volatile float g_lookSense; // a scene's own speed of looking (AimAssist_GetProfileSensitivity)
void vita_mission_light(Scene &s)
{
    s.fogs = 0; if (!com_spCampaign) return; float sense = 0; num("aim_view_sensitivity_override", &sense, 1); g_lookSense = sense;
    if (g_spFog.serial) memcpy(s.fog, g_spFog.v, sizeof s.fog), s.fogTime = g_spFog.seconds, s.fogs = g_spFog.serial;
    // The sun (R_SetSunLightOverride, R_UpdateLightsFromDvars): setsunlight's colour, made linear, times the strength the map has; without it the map's colour times r_lightTweakSunLight, which scripts slide up and down.
    float own[4], light = 0, dir[3]; if (gfxSun(own)) {
        const bool by = num("r_lightTweakSunLight", &light, 1) && fabsf(light - own[3]) > 0.01f, turned = num("r_lightTweakSunDirection", dir, 3) && (fabsf(dir[0] - s_sunAt[0]) > 0.01f || fabsf(dir[1] - s_sunAt[1]) > 0.01f);
        if (g_spSunLightOn) for (int k = 0; k < 3; ++k) { const float c = g_spSunLight[k]; s.sun[k] = (c > 0.04045f ? powf((c + 0.055f) / 1.055f, 2.4f) : c / 12.92f) * own[3]; } else for (int k = 0; k < 3; ++k) s.sun[k] = by ? own[k] / own[3] * light : own[k];
        static unsigned text; static float to[3]; static bool set; const unsigned q = SV_GetConfigstringConst(CS_SUNDIR); if (q != text) { text = q; const char *t = SL_ConvertToString(q, SCRIPTINSTANCE_SERVER); set = t && sscanf(t, "%f %f %f", to, to + 1, to + 2) == 3; } // setsundirection
        if (set) { s.sun[3] = 1; memcpy(s.sunDir, to, 12); } else
        if (g_spSunLightOn || by || turned) { s.sun[3] = 1; if (turned) AngleVectors(dir, s.sunDir, nullptr, nullptr); else s.sunDir[0] = s.sunDir[1] = s.sunDir[2] = 0; } }
    static unsigned fogs; static float was; if (fogs != g_spFog.serial || fabsf(was - s.sun[0]) > 0.1f) fogs = g_spFog.serial, was = s.sun[0], printf("VITA mission: fog %u: from %.0f, half at %.0f, colour %.2f %.2f %.2f x %.1f in %.1f s; sun %.2f %.2f %.2f\n", fogs, s.fog[0], s.fog[1], s.fog[4], s.fog[5], s.fog[6], s.fog[7], s.fogTime, s.sun[0], s.sun[1], s.sun[2]);
}
