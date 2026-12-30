// bake/census.cpp: what a map's surfaces are drawn with.   build/census zombie_theater
#include "zone.h"
int main(int n, char **a) {
    Zones Z; std::string m = n > 1 ? a[1] : "zombie_theater"; for (std::string s : { m, m + "_patch", std::string("common_zombie"), std::string("code_post_gfx") }) Z.add("build/kbz/" + s + ".kbz");
    u8 *w = Z.world(); int ns = W_(w, int, surfaceCount), nv = W_(w, int, draw__vertexCount), ni = W_(w, int, draw__indexCount); Surface *S = W_(w, Surface *, dpvs__surfaces); WVert *V = W_(w, WVert *, draw__vd__vertices); u16 *I = W_(w, u16 *, draw__indices);
    printf("%s: %d surfaces %d verts %d indices, layer data %d stream2 %d\n", *(char **)w, ns, nv, ni, W_(w, int, draw__vertexLayerDataSize), W_(w, int, draw__vertexStream2DataSize));
    BrushModel *B = W_(w, BrushModel *, models); int nm = W_(w, int, modelCount); printf("%d brush models: world %u surfaces; the others", nm, B[0].count); int o = 0, ot = 0; for (int i = 1; i < nm; ++i) { o += B[i].count; for (u32 k = 0; k < B[i].count; ++k) ot += S[B[i].start + k].t.tris; } printf(" %d surfaces %d triangles\n", o, ot);
    std::map<std::string, std::pair<int, double>> T; std::map<std::string, std::vector<std::string>> E; std::map<Material *, int> M; double all = 0; std::map<std::string, int> st;
    for (int i = 0; i < ns; ++i) { Surface &s = S[i]; Material *mt = Z.real(A_MATERIAL, s.mat); Techset *ts = Z.real(A_TECHSET, mt->techset); if (!mt || !ts) { static std::map<std::string,int> miss; if (!miss[mt ? mt->name : "null"]++) printf("surface %d: material %s techset %s, %d tris\n", i, mt ? mt->name : "null", ts ? ts->name : "null", s.t.tris); continue; } double ar = 0; for (int k = 0; k < s.t.tris; ++k) { float *p[3]; for (int j = 0; j < 3; ++j) p[j] = V[s.t.firstVertex + I[s.t.baseIndex + 3 * k + j]].p; float e[3], f[3]; for (int j = 0; j < 3; ++j) e[j] = p[1][j] - p[0][j], f[j] = p[2][j] - p[0][j]; double x = e[1]*f[2]-e[2]*f[1], y = e[2]*f[0]-e[0]*f[2], q = e[0]*f[1]-e[1]*f[0]; ar += sqrt(x*x+y*y+q*q) / 2; }
        auto &t = T[ts->name]; t.first += s.t.tris; t.second += ar; all += ar; if (!M[mt]++) E[ts->name].push_back(mt->name);
        int e = mt->entry[10]; char b[80]; snprintf(b, sizeof b, "tech10 %s state %08x %08x region %d", ts->tech[10] ? "yes" : "no ", e < mt->nState ? mt->state[e][0] : 0, e < mt->nState ? mt->state[e][1] : 0, mt->region); st[b] += s.t.tris; }
    std::vector<std::pair<double, std::string>> v; for (auto &t : T) v.push_back({ -t.second.second, t.first }); std::sort(v.begin(), v.end());
    printf("%zu materials, %zu technique sets\n", M.size(), T.size()); for (auto &x : v) printf("%5.1f%% %6d tris %3zu mats fmt? %s  e.g. %s\n", -100 * x.first / all, T[x.second].first, E[x.second].size(), x.second.c_str(), E[x.second][0].c_str());
    for (auto &x : st) printf("%7d %s\n", x.second, x.first.c_str());
}
