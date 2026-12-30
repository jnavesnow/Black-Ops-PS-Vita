// vita/aim.cpp: target assist and the knife's lunge
#pragma once
struct playerState_s; struct usercmd_s; extern bool g_aimOn;
void vita_aim_step(const playerState_s &ps, float fov); void vita_aim_knife(const playerState_s &ps, usercmd_s *cmd);
bool vita_aim_look(float x, float y, float side, const float *eye, float fov, float ads, float dt, float *slow, float *pitch, float *yaw);
