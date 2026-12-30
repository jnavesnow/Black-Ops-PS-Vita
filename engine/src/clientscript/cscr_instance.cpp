#include "cscr_instance.h"
#include "cscr_variable.h"
#include "cscr_stringlist.h"

#ifndef VITA_FAST
scrVarDebugPub_t gScrVarDebugPubBuff[2];
scrStringDebugGlob_t gScrStringDebugGlobBuff[2];
#endif

void __cdecl Scr_ClearScrVarDebugPub(scriptInstance_t inst)
{
#ifndef VITA_FAST
    gScrVarDebugPub[inst] = 0;
#endif
}

void __cdecl Scr_ResetScrVarDebugPub(scriptInstance_t inst)
{
#ifndef VITA_FAST
    gScrVarDebugPub[inst] = &gScrVarDebugPubBuff[inst];
#endif
}

void __cdecl Scr_ClearScrStringDebugGlob(scriptInstance_t inst)
{
#ifndef VITA_FAST
    gScrStringDebugGlob[inst] = 0;
#endif
}

void __cdecl Scr_ResetScrStringDebugGlob(scriptInstance_t inst)
{
#ifndef VITA_FAST
    gScrStringDebugGlob[inst] = &gScrStringDebugGlobBuff[inst];
#endif
}

