// mod (vita): what a mission of the campaign shows about its objectives, after the campaign program (SP 0x00643260
// the marks in the world, 0x0057D240 the list, 0x00783360 its line breaks). The server's text records are read
// directly (game_sp/g_scr_sp_campaign.cpp): server and player are one program here.
#include <cgame_mp/cg_local_mp.h>
#include <cgame/cg_hudelem.h>
#include <cgame/cg_drawtools.h>
#include <client/screen_placement.h>
#include <client_mp/cl_main_mp.h>
#include <client_mp/cl_cgame_mp.h>
#include <game_mp/g_main_mp.h>
#include <gfx_d3d/r_font.h>
#include <gfx_d3d/r_material.h>
#include <qcommon/common.h>
#include <stringed/stringed_hooks.h>
#include <ui/ui_main.h>
#include <ui/ui_atoms.h>
#include <ui/ui_shared.h>
#include <universal/q_shared.h>
#include <universal/com_math.h>
#include <game_sp/g_sp_campaign.h>
#include "cg_sp_hud.h"
#ifdef __vita__
Material *__cdecl CG_ObjectiveIcon(int localClientNum, int icon, int type);

struct SpObjective { int state, entNum[8], ring, icon, use3D, color; float origin[8][3], offset[3]; char text[256], text3D[128]; };
static SpObjective s_objective[32];
static unsigned s_seen[32];

static const char *value(const char *config, const char *key) { return Info_ValueForKey((char *)config, (char *)key); }
static int number(const char *config, const char *key) { const char *v = value(config, key); return *v ? atoi(v) : 0; }

// CG_ParseObjective: only what changed since the last look.
static void read()
{
    for ( int i = 0; i < 32; ++i )
    {
        if ( s_seen[i] == g_spObjectiveSerial[i] )
            continue;
        s_seen[i] = g_spObjectiveSerial[i];
        const char *config = g_spObjective[i];
        SpObjective &o = s_objective[i];
        const char *team = value(config, "t");
        if ( *config && *team && level.clients && atoi(team) != level.clients[0].sess.cs.team )
            continue;
        memset(&o, 0, sizeof o);
        for ( int &e : o.entNum )
            e = -1;
        o.state = *config ? number(config, "state") : 0;
        if ( !o.state )
            continue;
        I_strncpyz(o.text, value(config, "str"), sizeof o.text);
        I_strncpyz(o.text3D, value(config, "txt3d"), sizeof o.text3D);
        for ( int k = 0; k < 8; ++k )
        {
            char key[8];
            Com_sprintf(key, sizeof key, "org%d", k);
            const char *v = value(config, key);
            if ( *v )
                sscanf(v, "%f %f %f", &o.origin[k][0], &o.origin[k][1], &o.origin[k][2]);
            else
            {
                Com_sprintf(key, sizeof key, "ent%d", k);
                v = value(config, key);
                if ( *v )
                    o.entNum[k] = atoi(v);
            }
        }
        o.ring = number(config, "ring");
        o.icon = number(config, "icon");
        o.use3D = number(config, "use3d");
        o.color = number(config, "col3d");
        o.offset[0] = (float)number(config, "offx");
        o.offset[1] = (float)number(config, "offy");
        o.offset[2] = (float)number(config, "offz");
    }
}

// Ownerdraw 322. The numbers are the campaign's defaults of cg_objectiveIndicator*.
void CG_SP_DrawMissionMarks(int localClientNum)
{
    enum { CLOSE_ = 256, FAR_FADE = 8192, FAR_ = 512 };
    const cg_s *cgameGlob = CG_GetLocalClientGlobals(localClientNum);
    const ScreenPlacement *scrPlace = &scrPlaceView[localClientNum];
    Font_s *font = UI_GetFontHandle(scrPlace, 1, 1.0f);
    const float avg = (scrPlace->scaleVirtualToReal[0] + scrPlace->scaleVirtualToReal[1]) * 0.5f;
    const float pointerWidth = waypointOffscreenPointerWidth->current.value * scrPlace->scaleVirtualToReal[0];
    const float pointerHeight = waypointOffscreenPointerHeight->current.value * scrPlace->scaleVirtualToReal[1];
    const float pointerDistance = waypointOffscreenPointerDistance->current.value * avg;
    float threshold = waypointOffscreenDistanceThresholdAlpha->current.value * avg;
    if ( threshold < 0.1f )
        threshold = 0.1f;
    const float padding = 0.5f * pointerHeight + pointerDistance;
    static Material *here;
    if ( !here )
        here = Material_RegisterHandle("hud_onscreenobjectivepointer", 7);

    read();
    for ( const SpObjective &o : s_objective )
    {
        if ( !(o.use3D & 1) || (o.state != OBJST_ACTIVE && o.state != OBJST_CURRENT) || ((o.use3D >> 1) & 15) ) // the last: marks on a picture in a picture
            continue;
        for ( int k = 0; k < 8; ++k )
        {
            float at[3];
            if ( o.entNum[k] < 0 )
            {
                if ( o.origin[k][0] == 0.0f && o.origin[k][1] == 0.0f && o.origin[k][2] == 0.0f )
                    continue;
                Vec3Add(o.origin[k], o.offset, at);
            }
            else
            {
                if ( o.entNum[k] >= MAX_GENTITIES || !g_entities[o.entNum[k]].r.inuse )
                    continue;
                const gentity_s *e = &g_entities[o.entNum[k]];
                Vec3Add(e->r.currentOrigin, o.offset, at);
                if ( e->s.eType == ET_PLAYER || e->s.eType == ET_ACTOR )
                    at[2] += e->s.lerp.eFlags & 8 ? waypointPlayerOffsetProne->current.value : e->s.lerp.eFlags & 4 ? waypointPlayerOffsetCrouch->current.value : waypointPlayerOffsetStand->current.value;
            }
            static const float named[5][4] = { { 1.0f, 1.0f, 1.0f, 1.0f }, { 1.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f, 1.0f }, { 0.87843f, 0.95f, 0.9f, 1.0f } };
            float color[4] = { 1.0f, 0.94f, 0.0f, 1.0f }, pointerColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
            if ( o.color >= 1 && o.color <= 5 )
                Vec4Copy(named[o.color - 1], color);
            float screenPos[2], dir[2], away;
            WorldPosToScreenPos(localClientNum, at, screenPos);
            const float dist = Vec3Distance(cgameGlob->refdef.vieworg, at);
            if ( ClampScreenPosToEdges(localClientNum, screenPos,
                    waypointOffscreenPadLeft->current.value * scrPlace->scaleVirtualToReal[0] + padding, waypointOffscreenPadRight->current.value * scrPlace->scaleVirtualToReal[0] + padding,
                    waypointOffscreenPadTop->current.value * scrPlace->scaleVirtualToReal[1] + padding, waypointOffscreenPadBottom->current.value * scrPlace->scaleVirtualToReal[1] + padding, dir, &away)
                && away > 0.0f )
            {
                if ( threshold > away )
                    color[3] = color[3] / threshold * away;
                CL_DrawStretchPicPhysicalRotateXYW(pointerDistance * dir[0] + screenPos[0] - 0.5f * pointerWidth, pointerDistance * dir[1] + screenPos[1] - 0.5f * pointerHeight, dist, pointerWidth, pointerHeight,
                    0.0f, 0.0f, 1.0f, 1.0f, atan2f(dir[0], -dir[1]) * 57.29578f, color, cgMedia.offscreenObjectivePointer);
                continue;
            }
            char meters[32];
            const char *text = meters;
            if ( o.text3D[0] )
            {
                text = SEH_LocalizeTextMessage(o.text3D, "objective text", LOCMSG_SAFE);
                if ( *text == '*' )
                    continue;
            }
            else
            {
                const float m = dist * 0.0254f;
                Com_sprintf(meters, sizeof meters, m < 10.0f ? "%0.1fm" : "%0.0fm", m);
            }
            if ( CLOSE_ > dist )
                color[3] = pointerColor[3] = 1.0f - (CLOSE_ - dist) / (float)CLOSE_;
            else if ( dist > FAR_FADE )
                color[3] = pointerColor[3] = fmaxf(0.0f, 1.0f - (dist - FAR_FADE) / (float)CLOSE_);
            float scale = 1.0f;
            if ( CLOSE_ <= dist )
            {
                const float frac = fminf(1.0f, (dist - CLOSE_) / (float)(FAR_ - CLOSE_));
                scale = 0.5f * frac + (1.0f - frac);
            }
            const float textScale = R_NormalizedTextScale(font, 0.8f * scale), textScaleX = textScale * scrPlace->scaleRealToVirtual[1] * scrPlace->scaleVirtualToReal[0];
            CL_DrawStretchPicPhysicalW(screenPos[0] - 7.5f, screenPos[1], dist, 15.0f, 15.0f, 0.0f, 0.0f, 1.0f, 1.0f, pointerColor, here);
            CL_DrawTextPhysical((char *)text, 0x7FFFFFFF, font, screenPos[0] - R_TextWidth(text, 0x7FFFFFFF, font) * textScaleX * 0.5f, screenPos[1], dist, textScaleX, textScale, color, 3);
        }
    }
}

// The line of an objective that fits, broken after the last space; where the next one starts, or null at the end.
static const char *nextLine(const char *text, Font_s *font, float scale, int maxChars, int wrapWidth, int *lineChars)
{
    const char *at = text, *breakPos = text;
    int count = 0, breakCount = 0, width = 0;
    while ( *at )
    {
        const char *letterPos = at;
        const unsigned int letter = SEH_ReadCharFromString(&at, 0);
        if ( letter == '\n' )
        {
            *lineChars = count;
            return at;
        }
        ++count;
        if ( font )
            width = UI_TextWidth(text, count, font, scale);
        if ( letter > ' ' )
        {
            if ( count > maxChars || (font && width > wrapWidth) )
            {
                *lineChars = breakCount ? breakCount : count - 1;
                return breakCount ? breakPos : letterPos;
            }
            if ( !*at )
                breakCount = count;
            continue;
        }
        breakPos = at;
        breakCount = count;
    }
    *lineChars = breakCount;
    return nullptr;
}

// Ownerdraw 100: the list of the menu "objectiveinfo", while the scoreboard's button is held, 300 ms longer fading,
// and on the pause page.
void CG_SP_DrawMissionList(int localClientNum, const rectDef_s *rect, Font_s *font, float scale, const float *color, int textStyle)
{
    const cg_s *cgameGlob = CG_GetLocalClientGlobals(localClientNum);
    extern bool g_menuOver;
    float alpha = 1.0f;
    if ( !cgameGlob->showScores && !g_menuOver )
    {
        const float *fade = CG_FadeColor(cgameGlob->time, cgameGlob->scoreFadeTime, 300, 300);
        if ( !fade || fade[3] == 0.0f )
            return;
        alpha = fade[3];
    }
    const float active[4] = { 0.6f, 0.6f, 0.6f, alpha }, current[4] = { 1.0f, 1.0f, 1.0f, alpha }, done[4] = { 0.35f, 0.35f, 0.35f, alpha }, failed[4] = { 0.4f, 0.3f, 0.3f, alpha }, shadow[4] = { 0.0f, 0.0f, 0.0f, alpha };
    const ScreenPlacement *scrPlace = &scrPlaceView[localClientNum];
    const float textHeight = (float)UI_TextHeight(font, scale), rowHeight = textHeight > rect->h ? textHeight : rect->h, top = rect->y - textHeight;
    float y = rect->y, lastY = 0.0f;

    read();
    for ( const SpObjective &o : s_objective )
    {
        Material *icon = nullptr;
        switch ( o.state )
        {
        case OBJST_ACTIVE:
        case OBJST_CURRENT:
            if ( o.icon )
                icon = CG_ObjectiveIcon(localClientNum, o.icon, 0);
            color = o.state == OBJST_ACTIVE ? active : current;
            break;
        case OBJST_INVISIBLE:
            y += rowHeight + 4.0f;
            continue;
        case OBJST_DONE:
            color = done;
            break;
        case OBJST_FAILED:
            color = failed;
            break;
        default:
            continue;
        }
        if ( icon )
        {
            lastY = y - rect->h;
            CL_DrawStretchPic(scrPlace, rect->x, lastY, rect->w, rect->h, rect->horzAlign, rect->vertAlign, 0.0f, 0.0f, 1.0f, 1.0f, color, icon);
        }
        const float textX = rect->x + rect->w + 12.0f;
        for ( const char *text = SEH_LocalizeTextMessage(o.text, "objective text", LOCMSG_SAFE); text; )
        {
            int chars;
            const char *next = nextLine(text, font, scale, 52, 530, &chars);
            if ( chars )
            {
                lastY = y + (textHeight - rect->h) * 0.5f;
                UI_DrawText(scrPlace, (char *)text, chars, font, textX, lastY, rect->horzAlign, rect->vertAlign, scale, color, textStyle);
                y += rowHeight + 4.0f;
            }
            text = next;
        }
    }
    const float height = lastY - top;
    if ( lastY == 0.0f || height == 0.0f ) // the line between icons and text
        return;
    const float lineWidth = (float)(int)(ScrPlace_HiResGetScale() * scrPlace->scaleVirtualToReal[0]);
    const float lineX = (float)ScrPlace_ApplyX(scrPlace, (12.0f - lineWidth) * 0.5f + rect->w + rect->x, rect->horzAlign);
    UI_FillRect(scrPlace, lineX + lineWidth, top + 1.0f, 1.0f, height, 5, rect->vertAlign, shadow);
    UI_FillRect(scrPlace, lineX, top, lineWidth, height, 5, rect->vertAlign, color);
}
#endif
