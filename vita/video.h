// The game's videos, played by the Vita's own video chip (bake/video.sh makes them from the Bink files). Everything here is for the picture's thread.
#pragma once
#include <psp2/gxm.h>
bool videoPlay(const char *path, bool circle, bool sound); // false: not there
void videoHold(bool on); void videoStop(void); bool videoOn(void); float videoAt(void); // seconds
const SceGxmTexture *videoPicture(void);                   // the picture for now; null: none yet
void videoSay(void);
extern volatile unsigned g_videoKeep; unsigned videoRoom(void); // bytes a level still needs of the video memory; bytes a film may have
