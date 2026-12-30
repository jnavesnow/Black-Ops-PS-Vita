// vita/bonecam.h: for the original's cameras (cg_camera.cpp, cg_view_mp.cpp): the bones of a thing come from the server's own poses, the only ones on the Vita (cgame.cpp).
#pragma once
#include <cstddef>
bool vita_tag_matrix(int ent, unsigned int tag, float (*to)[3]);
static inline int vitaBoneMatrix(const cpose_t *p, unsigned int tag, float (*axis)[3], float *org) { const centity_s *c = (const centity_s *)((const char *)p - offsetof(centity_s, pose)); float m[4][3]; if (!vita_tag_matrix(c->nextState.number, tag, m)) return 0; memcpy(axis, m, 36); memcpy(org, m[3], 12); return 1; }
static inline int vitaBonePlace(const cpose_t *p, unsigned int tag, float *org) { float a[3][3]; return vitaBoneMatrix(p, tag, a, org); }
#define Com_GetClientDObj(number, client) Com_GetServerDObj(number)
#define CG_DObjGetWorldTagMatrix(pose, obj, tag, axis, org) vitaBoneMatrix(pose, tag, axis, org)
#define CG_DObjGetWorldTagPos(pose, obj, tag, org) vitaBonePlace(pose, tag, org)
