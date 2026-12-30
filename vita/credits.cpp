// vita/credits.cpp: the names that run up the screen: ownerdraw 370 of the page "credits" and its command credits_start (SP 0x005B18B0, 0x00670270, 0x008313A0). The rows are the game's own table credits_pc.csv:
// text, how it comes in (1: from the side, 4: under the last one, 8: right of the last one, 16: empty rows that fill the page), step, size in hundredths, side (1 middle, 2 right), x, y, width, height, how fast.
#include "bo1_web_prelude.h"
#include <qcommon/cmd.h>
#include <qcommon/common.h>
#include <gfx_d3d/r_rendercmds.h>
#include <stringed/stringed_hooks.h>
#include <ui/ui_main.h>
#include <universal/com_stringtable.h>
#include <universal/dvar.h>
unsigned int __cdecl Sys_Milliseconds();
namespace { struct Row { const char *text; int way, step, x, y, w, h, fast, side; float size; }; }
enum { ROWS = 75 }; static const float WHITE[4] = { 1, 1, 1, 1 }; static Row s_row[ROWS]; static int s_rows, s_next; static bool s_end; static const StringTable *s_table; static uint32_t s_last; static float s_owed;
static void start(void) { XAssetHeader h; h.stringTable = nullptr; StringTable_GetAsset("credits_pc.csv", &h); s_table = h.stringTable; s_rows = s_next = 0; s_end = false; s_last = 0; s_owed = 0; printf("VITA credits: %d rows\n", s_table ? s_table->rowCount : 0); }
static void say(int client, const char *what) { if (Dvar_GetBool("ui_menuLvlNotify")) Cbuf_AddText(client, va("cmd mlvl credits %s\n", what)); }
void vita_credits_start(int client) { start(); say(client, "start"); }
static int cell(int column) { return atoi(StringTable_GetColumnValueForRow(s_table, s_next, column)); }
void vita_credits_draw(int client, const rectDef_s *box, Font_s *font, float scale, int style)
{
    if (!s_rows) { if (s_end) { say(client, "done"); s_end = false; } if (!s_table || !s_next || s_next >= s_table->rowCount) start(); } if (!s_table) return;
    // The original moves them once a picture, at sixty a second.
    const uint32_t now = Sys_Milliseconds(); s_owed += s_last ? fminf((now - s_last) * 0.06f, 12) : 1; s_last = now; int moves = (int)s_owed; s_owed -= moves; int bottom = 0, right = 0;
    for (int i = 0; i < s_rows; ++i)
    {
        Row &r = s_row[i]; if (r.way == 0) r.y += r.step * r.fast * moves; else if (r.way == 1) r.x += r.step * r.fast * moves; const float b = r.y + r.h, e = r.x + r.w;
        if (r.step < 0 ? box->y > b || box->x > e : b >= box->h + box->y || e >= box->w + box->x) { memmove(&r, &r + 1, (s_rows - i - 1) * sizeof r); --s_rows; --i; continue; } if (b > bottom) bottom = (int)b; if (e > right) right = (int)e;
    }
    while (s_rows < ROWS)
    {
        if (s_next >= s_table->rowCount) { s_end = true; break; } const int way = cell(2);
        if (way & 16) { for (int i = s_rows; i < ROWS; ++i) s_row[s_rows++] = { "", way & 3, cell(3), cell(6), cell(7) + cell(9) * i, cell(8), cell(9), cell(10), cell(5), 1 }; ++s_next; bottom = s_row[ROWS - 1].y + s_row[ROWS - 1].h; continue; }
        Row &r = s_row[s_rows]; r.text = StringTable_GetColumnValueForRow(s_table, s_next, 1); if (*r.text == '@') r.text = SEH_LocalizeTextMessage(r.text + 1, "credits", LOCMSG_SAFE);
        r.size = cell(4) * 0.01f; r.way = way & 3; r.step = cell(3); r.w = cell(8); r.h = cell(9); if (r.h < 0) r.h = UI_TextHeight(font, r.size * scale); r.y = way & 4 ? bottom : cell(7); r.x = way & 8 ? right : cell(6);
        if (r.y + r.h > bottom) bottom = r.y + r.h; if (r.x + r.w > right) right = r.x + r.w; r.fast = cell(10); r.side = cell(5); ++s_next; ++s_rows;
    }
    for (int i = 0; i < s_rows; ++i)
    {
        const Row &r = s_row[i]; if (!*r.text || (*r.text == ' ' && !r.text[1]) || r.y > box->h || r.y + r.h < 0) continue; float x = r.x; if (r.side == 1) x += r.w * 0.5f - (UI_TextWidth(r.text, 0, font, r.size * scale) >> 1); else if (r.side == 2) x += r.w - UI_TextWidth(r.text, 0, font, r.size * scale);
        UI_DrawText(&scrPlaceView[0], (char *)r.text, 0x7FFFFFFF, font, x + box->x, r.y + box->y, box->horzAlign, box->vertAlign, r.size * scale, WHITE, style);
    }
}
