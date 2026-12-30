// Settings that only the PC's renderer makes, but that the client's game code reads without asking whether they are there: a grenade's explosion read r_watersim_enabled and stopped the
// game (test 8b). Here each stands for "off" / 0. Those that the code asks for first (r_mod_fxElems, r_zombieDisableSlideEffect) stay missing. tools/nodvars.py looks for more of them.
#include "bo1_web_prelude.h"
#include <gfx_d3d/r_dvars.h>
#include <gfx_d3d/r_water_sim.h>
#include <stdio.h>
void vita_no_dvars(void)
{
    alignas(8) static char none[sizeof(dvar_s)]; const dvar_s *const off = (const dvar_s *)none;
    const dvar_s **all[] = { &r_watersim_enabled, &r_reflectionProbeGenerate, &r_missile_cam_debug_display, &r_extracam_custom_aspectratio, &r_vsync, &r_enablePlayerShadow, &r_lockPvs, &r_flashLightRange, &r_flameFX_enable, &r_flameFX_distortionScaleFactor, &r_flameFX_magnitude,
        &r_flameFX_FPS, &r_flameFX_fadeDuration, &r_waterSheetingFX_allowed, &r_waterSheetingFX_enable, &r_waterSheetingFX_distortionScaleFactor, &r_waterSheetingFX_magnitude, &r_waterSheetingFX_radius, &r_waterSheetingFX_fadeDuration };
    int n = 0; for (const dvar_s **p : all) if (!*p) *p = off, ++n; printf("VITA client: %d settings of the PC's renderer stand for off\n", n);
}
