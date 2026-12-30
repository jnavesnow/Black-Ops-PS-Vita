// build/outdoor <zone> [x y z]...: the level's map of roofs (GfxWorld outdoorImage), by which the PC hides rain, snow and drips that are under one: what it says at these places.
#include "zone.h"
#include "tex.h"
int main(int n, char **a) {
    Zones Z; Z.add("build/kbz/" + std::string(a[1]) + ".kbz"); zipAll(std::string(getenv("HOME")) + "/Documents/Call of Duty - Black Ops/main"); u8 *G = Z.world(); if (!G) return puts("no world"), 1; const float (*m)[4] = (const float (*)[4])(G + 1096); Image *im = Z.real(A_IMAGE, *(Image **)(G + 1160));
    for (int i = 0; i < 4; ++i) printf("%g %g %g %g\n", m[i][0], m[i][1], m[i][2], m[i][3]); if (!im) return puts("no picture"), 1; printf("picture %s\n", im->name); Picture P = picture(im, 4096); if (P.l.empty()) return puts("empty"), 1; Pix &p = P.l[0]; printf("%d x %d\n", p.w, p.h);
    int lo = 255, hi = 0; for (int i = 0; i < p.w * p.h; ++i) lo = std::min<int>(lo, p.p[i * 4]), hi = std::max<int>(hi, p.p[i * 4]); printf("values %d to %d\n", lo, hi);
    for (int i = 2; i + 2 < n; i += 3) { const float w[3] = { (float)atof(a[i]), (float)atof(a[i + 1]), (float)atof(a[i + 2]) }; float q[3]; for (int k = 0; k < 3; ++k) q[k] = w[0] * m[0][k] + w[1] * m[1][k] + w[2] * m[2][k] + m[3][k]; const int x = q[0] * p.w, y = q[1] * p.h; if (x < 1 || y < 1 || x >= p.w - 1 || y >= p.h - 1) { printf("%g %g %g: off the map\n", w[0], w[1], w[2]); continue; }
        const float roof = p.at(x, y)[0] / 255.0f; printf("%g %g %g: place %.3f, roof %.3f (at height %.0f): %s\n", w[0], w[1], w[2], q[2], roof, (roof - m[3][2]) / m[2][2], q[2] > roof ? "in the open" : "under a roof"); }
}
