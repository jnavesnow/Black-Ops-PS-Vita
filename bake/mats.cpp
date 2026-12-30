// build/mats <zone,zone...> [2d|all] [part of a name]: the materials of zones with their techniques, states, pictures and constants; "2d" lists only those with more than one picture.
#include "zone.h"
#include "tex.h"
int main(int n, char **a) {
    Zones Z; std::string zs = a[1]; for (size_t p = 0; p < zs.size();) { size_t e = zs.find(',', p); if (e == std::string::npos) e = zs.size(); Z.add("build/kbz/" + zs.substr(p, e - p) + ".kbz"); p = e + 1; } const bool two = n > 2 && !strcmp(a[2], "2d");
    for (auto &i : Z.by) if (i.first.first == A_MATERIAL) { Material *m = (Material *)i.second; Techset *t = Z.real(A_TECHSET, m->techset); if (!t || (two && (!strstr(t->name, "2d") || m->nTex < 2)) || (n > 3 && !strstr(m->name, a[3]))) continue; printf("%s: %s state %08x sort %d |", m->name, t->name, m->nState ? m->state[0][0] : 0, m->sortKey);
        for (int k = 0; k < m->nTex; ++k) { Image *im = Z.real(A_IMAGE, m->tex[k].image); printf(" %x/%d/%02x=%s", m->tex[k].hash, m->tex[k].semantic, m->tex[k].sampler, im ? im->name : "?"); } printf(" |"); for (int k = 0; k < m->nConst; ++k) printf(" %.12s(%g %g %g %g)", m->consts[k].name, m->consts[k].v[0], m->consts[k].v[1], m->consts[k].v[2], m->consts[k].v[3]); puts(""); }
}
