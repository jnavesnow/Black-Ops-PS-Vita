// The game's own menus (menu.cpp).
#pragma once
extern char g_filmName[64]; extern bool g_filmCircle; extern volatile unsigned g_filmTurn; // the level's video (start3dcinematic); "": none
extern bool g_menuOpen, g_menuLevel, g_menuOver; extern volatile bool g_pauseAsk, g_settingsShown; bool vita_paused(void); /* over: the game's own pause menu stands over the level; ask: START was pressed; shown: the port's own list is open */                                      // a menu has the pad; the level is the main menu
extern bool g_front; void vita_front_step(void); int vita_menu_ms(void); bool vita_menu_begin(void); /* the multiplayer game's main menu: no level runs (front.cpp); the menus' clock */
void vita_ui3d_begin(void);                                               // before the player's scripts, which place the windows
void vita_menu_step(void); void vita_menu_pad(unsigned buttons, float lx, float ly); void vita_menu_touch(bool down, int x, int y);
void vita_server_command(int client, const char *c); bool vita_client_text(const char *t); // from the engine: SV_AddServerCommand, Cbuf_AddText
extern volatile bool g_settingsOpen, g_settingsReset;                      // the menu's Settings page asks for the list of settings (show.cpp), or for all of them as they were at first
extern int g_padInvert, g_padSense, g_padSticks, g_padButtons; extern volatile bool g_padSave; enum { SENSES = 10 }; extern const float SENSE[SENSES]; // the game's own page Settings, Controls, Gamepad (show.cpp): look inversion, look sensitivity, stick layout, button layout
extern float g_volume[5]; void vita_volumes_read(void), vita_volumes_step(void); // the menu's Sound page: voice, music, sfx, cinematic, master; kept on the card
