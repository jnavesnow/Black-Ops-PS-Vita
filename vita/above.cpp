// Dead Ops Arcade: the camera above the arena and the two sticks, worked out as the game's own program does it (BlackOpsZm.exe: the view 0x00414BB0, the sticks 0x00541800 and 0x008764D7).
#include "bo1_web_prelude.h"
#include <game_mp/g_main_mp.h>
#include <game_mp/g_utils_mp.h>
#include <server_mp/sv_main_mp.h>
#include <server/sv_game.h>
#include <bgame/bg_misc.h>
#include <universal/com_math.h>
#include <universal/com_math_anglevectors.h>
#include "scene.h"
#include "join.h"
volatile bool g_watchFar; int vita_above_mode(void) { return player_topDownCamMode ? player_topDownCamMode->current.integer : 0; }
static bool plays(int i) { return g_entities[i].r.inuse && g_entities[i].client && g_entities[i].client->sess.connected == CON_CONNECTED; }
void vita_above(Scene &s, const playerState_s &ps)
{
    const int mode = vita_above_mode(); s.above = mode > 0; s.exposure = 0; s.sun[3] = 0; s.watch = (ps.otherFlags & 2) && (ps.clientNum != g_me || ps.deltaTime /* one's own last kill, for all to see */); if (!s.watch) g_watchFar = false; { const dvar_s *d = Dvar_FindVar("cg_thirdPerson"); if (d && !!d->current.integer != g_watchFar) Dvar_SetIntByName("cg_thirdPerson", g_watchFar); }
    if (!mode && s.watch && g_watchFar && !ps.deltaTime) // CG_OffsetChaseCamView: from the eye 120 back, as the player looks round, not through walls
    {
        if (g_view.own) s.angles[0] = g_view.pitch, s.angles[1] = g_view.yaw; s.angles[2] = 0; float f[3], to[3], lo[3] = { -4, -4, -4 }, hi[3] = { 4, 4, 4 }; AngleVectors(s.angles, f, nullptr, nullptr); for (int k = 0; k < 3; ++k) to[k] = s.eye[k] - 120 * f[k]; trace_t t; memset(&t, 0, sizeof t); col_context_t c; G_TraceCapsule(&t, s.eye, lo, hi, to, ps.clientNum, 0x810011, &c); for (int k = 0; k < 3; ++k) s.eye[k] += (to[k] - s.eye[k]) * t.fraction; s.above = true;
    }
    if (!mode) return;
    { // each round has a light of its own: maps/createart/zombietron_art, setup_random_sun
        auto num = [](const char *name, float *o, int n) { const dvar_s *d = Dvar_FindVar(name); if (!d) return false; const char *t = Dvar_DisplayableValue(d); return t && sscanf(t, "%f %f %f", o, o + 1, o + 2) >= n; }; float on[3] = {}, x[3] = {}, c[3] = {}, a[3] = {};
        if (num("r_exposureTweak", on, 1) && on[0] && num("r_exposureValue", x, 1)) s.exposure = x[0]; else { const dvar_s *d = Dvar_FindVar("r_exposureTweak"); if (d && !strcmp(Dvar_DisplayableValue(d), "on") && num("r_exposureValue", x, 1)) s.exposure = x[0]; }
        if (num("r_lightTweakSunLight", x, 1) && num("r_lightTweakSunColor", c, 3) && num("r_lightTweakSunDirection", a, 3)) { for (int k = 0; k < 3; ++k) s.sun[k] = c[k] * x[0]; s.sun[3] = 1; AngleVectors(a, s.sunDir, nullptr, nullptr); static float last[4]; if (last[0] != c[0] || last[1] != c[2] || last[2] != x[0] || last[3] != a[0]) last[0] = c[0], last[1] = c[2], last[2] = x[0], last[3] = a[0], printf("VITA sun: %g x %g %g %g, from %g %g, exposure %g\n", x[0], c[0], c[1], c[2], a[0], a[1], s.exposure); }
    }
    const float *A = player_topDownCamAngles->current.vector, *C = player_topDownCamCenterPos->current.vector, *O = player_topDownCamOffset->current.vector; static float last[3]; static int at;
    s.angles[0] = A[0]; s.angles[1] = mode == 1 ? ps.viewangles[1] : A[1]; s.angles[2] = mode == 1 ? 0 : A[2]; float eye[3];
    if (mode != 3) for (int k = 0; k < 3; ++k) eye[k] = (mode == 4 ? C[k] : ps.origin[k]) + O[k];
    else
    {
        float f[3], r[3], u[3], lo[3] = { 131072, 131072, 131072 }, hi[3] = { -131072, -131072, -131072 }; AngleVectors(s.angles, f, r, u); int many = 0; auto add = [&](const float *p) { for (int k = 0; k < 3; ++k) lo[k] = fminf(lo[k], p[k]), hi[k] = fmaxf(hi[k], p[k]); };
        for (int i = 0; i < 4; ++i) if (plays(i)) add(g_entities[i].r.currentOrigin), ++many;
        if (!many) add(C); const float wide[2] = { fabsf(hi[0] - lo[0]), fabsf(hi[1] - lo[1]) }; add(C); float mid[3]; for (int k = 0; k < 3; ++k) { mid[k] = (lo[k] + hi[k]) * 0.5f; if (many <= 1) mid[k] = C[k] + (mid[k] - C[k]) * 1.4f; }
        for (int k = 0; k < 3; ++k) eye[k] = mid[k] - f[k] * O[2] - r[k] * O[0] + u[k] * O[1]; // the axes go forward, left, up
        const float a = wide[1] > 200 ? (wide[1] - 200) / 1600 : 0, b = wide[0] > 50 ? (wide[0] - 50) / 550 : 0; if (wide[0] > 50) eye[1] += (C[1] - eye[1]) * fminf(1, b); const float m = fmaxf(a, b); // several players: further away
        const float more = many > 1 ? 150 * m + (m > 1 ? 200 * m : 200) : 350 * m; for (int k = 0; k < 3; ++k) eye[k] -= f[k] * more;
        float d = 0; for (int k = 0; k < 3; ++k) d += (eye[k] - last[k]) * (eye[k] - last[k]); if (d < 1e6f && level.time - at < 200) { const float part = 1 - powf(1 - 5 / 60.0f, 3); for (int k = 0; k < 3; ++k) eye[k] = last[k] + (eye[k] - last[k]) * part; } // 5 times the picture's time, three pictures a step; another arena: at once
    }
    at = level.time; for (int k = 0; k < 3; ++k) last[k] = s.eye[k] = eye[k];
}
// Where the player faces: the right stick from 0.3 on, else the way they walk, else as before. From 0.9 on the right stick shoots by itself.
float vita_above_yaw(float lx, float ly, float rx, float ry, float was, bool *fire)
{
    const float r = sqrtf(rx * rx + ry * ry), l = sqrtf(lx * lx + ly * ly), cam = player_topDownCamAngles->current.vector[1]; *fire = r > 0.9f; if (r > 0.3f) return cam + atan2f(-rx, -ry) * 57.29578f; return l > 0.3f ? cam + atan2f(-lx, -ly) * 57.29578f : was;
}
