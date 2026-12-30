// What the player chose for the gun in the hand (camouflage, glass, shape and colour of a sight's dot), gold, and what the Pack-a-Punch does to it: the original's WeaponOptions::SetupWeaponOptionsRender
// (cgame/cg_weapon_options.cpp) by names only, out of the same table, for the picture (gfxmove.h, wears()). The table's cells stay where they are as long as the program runs.
#include "bo1_web_prelude.h"
#include <bgame/bg_weapons_def.h>
#include <universal/com_stringtable.h>
bool Com_SPGame();
#include "gfx.h"
#include "looks.h"
static const StringTable *table() { static const StringTable *t; static bool was; if (!was) { was = true; XAssetHeader h; h.data = nullptr; StringTable_GetAsset(Com_SPGame() ? "weaponoptions.csv" : "mp/weaponoptions.csv", &h); t = h.stringTable; printf("VITA weapon looks: %d rows\n", t ? t->rowCount : -1); } return t; }
static const char *cell(const StringTable *t, int row, int col) { const char *s = row >= 0 && col < t->columnCount ? StringTable_GetColumnValueForRow(t, row, col) : nullptr; return s && *s ? s : nullptr; }
static int rowOf(const StringTable *t, const char *kind, int n) { for (int y = 0; y < t->rowCount; ++y) { const char *k = cell(t, y, 1), *c = cell(t, y, 0); if (k && c && !strcmp(k, kind) && atoi(c) == n) return y; } return -1; }
static bool same(const char *a, const char *b) { return a && b && !strcasecmp(a, b); }
void vita_gun_look(GunLook &l, const WeaponVariantDef *v, unsigned options)
{
    memset(&l, 0, sizeof l); l.colour[0] = 1; const StringTable *t = options & 0x7FFFF ? table() : nullptr; if (!t || !v || !v->weapDef) return; static unsigned last, id; static const WeaponVariantDef *lastV; if (last != options || lastV != v) last = options, lastV = v, ++id; l.id = id;
    const int camo = options & 0x3F, lens = options >> 6 & 0xF, dot = options >> 10 & 0x3F, colour = options >> 16 & 7;
    if (camo)
    {
        const int to = rowOf(t, "camo", camo), from = rowOf(t, "camo", 0); int gun = -1; for (int y = 0; y < t->rowCount && gun < 0; ++y) if (same(cell(t, y, 1), "weapon") && same(cell(t, y, 2), v->weapDef->parentWeaponName)) gun = y;
        if (same(cell(t, to, 2), "gold"))
        {
            const char *n = v->szInternalName; const int with = strstr(n, "_acog") ? 0 : strstr(n, "_elbit") ? 1 : strstr(n, "_ir") ? 2 : strstr(n, "_reflex") ? 3 : strstr(n, "_vzoom") ? 4 : -1; int g = 0, b = 0;
            for (int c = 5; c < 9; ++c) if (const char *m = cell(t, gun, c)) l.gold[g++] = m; if (with >= 0) if (const char *m = cell(t, gun, 13 + with)) l.gold[g++] = m; for (int c = 9; c < 13; ++c) if (const char *m = cell(t, gun, c)) l.black[b++] = m; if (with >= 0) if (const char *m = cell(t, gun, 18 + with)) l.black[b++] = m;
        }
        else if (gun >= 0 && to >= 0)
        {
            const char *base[2] = { cell(t, gun, 3), cell(t, gun, 4) }, *plain = cell(t, from, 2); auto column = [&](const char *p, int other) { for (int c = 0; c < 10; ++c) if (same(cell(t, from, 2 + c), p)) return c; return other; }; int k = 0; // which column of the table: the first or second when the gun's own is not among the first ten
            for (int i = 0; i < 2; ++i) if (base[i]) l.camo[k][0] = base[i], l.camo[k++][1] = cell(t, to, 2 + column(base[i], i)); if (!same(base[0], plain) && !same(base[1], plain)) l.camo[k][0] = plain, l.camo[k][1] = cell(t, to, 2);
        }
    }
    if (lens) for (int k = 0; k < 2; ++k) l.lens[k][0] = cell(t, rowOf(t, "lens", 0), 3 + k), l.lens[k][1] = cell(t, rowOf(t, "lens", lens), 3 + k);
    if (dot) l.dot[0] = cell(t, rowOf(t, "reticle", 0), 2), l.dot[1] = cell(t, rowOf(t, "reticle", dot), 2);
    if (colour) if (const char *c = cell(t, rowOf(t, "reticle_color", colour), 2)) { int r = 255, g = 0, b = 0; if (sscanf(c, "%d %d %d", &r, &g, &b) == 3) l.colour[0] = r / 255.0f, l.colour[1] = g / 255.0f, l.colour[2] = b / 255.0f; }
}
