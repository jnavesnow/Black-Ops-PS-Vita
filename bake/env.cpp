// bake/env.cpp: the PC's reflection cubes of a map for the Vita (vita/gfxpack.h, GeHead).   build/env zombie_theater build/zombie_theater.env
#include "tex.h"
#include "../vita/gfxpack.h"
struct Probe { float o[3]; Image *im; float (*vol)[6][4]; u32 vols; }; static_assert(sizeof(Probe) == 40, "");
int main(int n, char **a) {
    if (n < 3) return 1; Zones Z; Z.add(std::string("build/kbz/") + a[1] + ".kbz"); u8 *G = Z.world(); const u32 c = W_(G, u32, draw__reflectionProbeCount); Probe *P = W_(G, Probe *, draw__reflectionProbes);
    GeHead h = { GE_MAGIC, GE_VERSION, 0, 0, 64, 7, 0, 0 }; std::vector<GeProbe> pr; std::vector<float> rooms; std::vector<u8> d;
    for (u32 i = 1; i < c; ++i) { // 0 is the black one, for what is nowhere
        Image *m = Z.real(A_IMAGE, P[i].im); if (!m || !m->load || m->mapType != 5 || m->load->format != 0x31545844 || m->w < 64) { printf("cube %u: of another kind, left out\n", i); continue; }
        GeProbe q = {}; memcpy(q.org, P[i].o, 12); q.room = rooms.size() / 24; q.rooms = P[i].vols; for (u32 k = 0; k < P[i].vols; ++k) rooms.insert(rooms.end(), P[i].vol[k][0], P[i].vol[k][0] + 24); pr.push_back(q);
        for (int f = 0; f < 6; ++f) { const u8 *s = m->load->data + m->load->size / 6 * f, *e = s + m->load->size / 6; for (int w = m->w; w; w /= 2) { const int b = levelBytes(11, w, w); if (s + b > e) { printf("cube %u: levels are missing\n", i); return 1; } if (w <= 64) { Pix p; p.size(w, w); undxt(s, 11, p); encode(p, T_8888, d); } s += b; } while (d.size() % 2048) d.push_back(0); }
        printf("cube %u at %.0f %.0f %.0f, %u rooms\n", i, q.org[0], q.org[1], q.org[2], q.rooms); }
    h.probes = pr.size(); h.rooms = rooms.size() / 24; if (!h.probes) { puts("no cubes"); return 1; } h.bytes = d.size() / h.probes; const u32 small = sizeof h + pr.size() * sizeof pr[0] + rooms.size() * 4; h.at = (small + 255) & ~255u;
    std::vector<u8> z(h.at - small); FILE *f = fopen(a[2], "wb"); if (!f) return 1; fwrite(&h, 1, sizeof h, f); fwrite(pr.data(), sizeof pr[0], pr.size(), f); fwrite(rooms.data(), 4, rooms.size(), f); fwrite(z.data(), 1, z.size(), f); fwrite(d.data(), 1, d.size(), f); fclose(f); printf("%s: %u cubes of %u KB\n", a[2], h.probes, h.bytes >> 10);
}
