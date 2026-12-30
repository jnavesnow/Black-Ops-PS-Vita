#pragma once
// mod (vita): what the campaign keeps beside the engine's own level data (g_scr_sp_campaign.cpp)
extern char g_spObjective[32][1024];
extern unsigned int g_spObjectiveSerial[32]; // counts up with every change of the record
extern unsigned int g_spCellsOff[32];
extern float g_spSunLight[6]; extern bool g_spSunLightOn;
struct SpFog { float v[9], seconds; unsigned int serial; }; // start, half distance, half height, base height, red, green, blue, scale, opacity
extern SpFog g_spFog; // the last setvolfog of a mission
extern unsigned __int16 g_spLookAtText[1024][2]; // setlookattext on any entity: the name, and the line below it
extern int g_entsWithRopes[64], g_entsWithRopesCount;
void G_SP_CampaignReset(); // before a mission's scripts are loaded
extern bool g_spScriptUse; // a script seats somebody in a vehicle, not the use button
void G_SP_FreeLookAtText(int entity);
