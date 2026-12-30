// What the test without a picture shows: filled by the engine's server thread (test.cpp), drawn by screen.cpp.
#pragma once
struct VitaDot { float x, y; int what; }; // what: 1 zombie, 2 dead
struct VitaTest
{
    volatile int running, frames; int levelTime, alive, dead, killed, round, score, health, inuse;
    float mean, p50, p99, worst, part[12]; int windows; float worstEver; double sumMean;
    float player[3], yaw; int dots; VitaDot dot[64];
    const float *(*node)(int i); int nodes; // the map's path nodes, for its shape
    unsigned pmemLow, pmemHigh, pmemSize;
};
extern VitaTest g_vitaTest; extern "C" { extern char g_vitaTitle[64]; void vita_screen_start(const char *map); int vita_menu(void); void vita_step(const char *what); void vita_affinity(const char *thread); extern volatile unsigned g_vitaPadTime; void vita_sticks(float *lx, float *ly, float *rx, float *ry, unsigned *buttons); }
