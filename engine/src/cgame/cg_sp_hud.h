#pragma once
// zombies: SP client HUD pieces (cg_sp_hud.cpp). Called only in zombiemode, except the dvar registration.
struct rectDef_s;

void CG_SP_RegisterScoreBarDvars();
void CG_SP_SetupScoreboardDvars();
bool CG_SP_OwnerDraw_MiniScoreboard(int localClientNum, const rectDef_s *rect);
#ifdef __vita__
void CG_SP_OwnerDraw_ArcadeScores(int localClientNum, const rectDef_s *rect);
void CG_SP_DrawMissionMarks(int localClientNum); // cg_sp_objectives.cpp
void CG_SP_DrawMissionList(int localClientNum, const struct rectDef_s *rect, struct Font_s *font, float scale, const float *color, int textStyle);
void CG_SP_DrawObjectiveMarks(int localClientNum);
extern int g_vitaArcade[4][5];
#endif
int CG_SP_DrawScoreboard(int localClientNum);
void CG_SP_DrawIntermission(int localClientNum);
extern const struct dvar_s *cg_defaultFadeScreenColor; // SP 0x02FF67E8
void CG_SP_ScreenFadeIn(int localClientNum, int delayMs, int fadeMs); // SP 0x00403030
void CG_SP_DrawScreenFade(int localClientNum); // SP 0x00771D20
void CG_SP_ScreenFade(int localClientNum, int r, int g, int b, int a, int startTime, int duration, bool hold); // SP 0x0041EF70
void CG_SP_Fade_f(); // SP 0x00770AE0, console command "fade"
void CG_SP_Silence_f(); // SP 0x00770CA0, console command "silence"
void CG_SP_RefreshAllHudFades(int localClientNum); // SP 0x004E31F0
