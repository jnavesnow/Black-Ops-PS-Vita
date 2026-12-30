// "vita_heavy 1" (a test): what the draws of one picture are, and how many would be left if like were drawn with like.
#pragma once
#include <set>
#include <tuple>
#include <vector>
struct HeavyDraw { int inst, part, tris; float far, size; }; static std::vector<HeavyDraw> *s_hd; static std::vector<int> *s_hw; // still parts; walls' groups in sight
static void heavyDraws(void)
{
    if (!s_hd || !s_hw) return; int n = (int)s_hd->size(), by[5] = {}, tri[5] = {}, close[4] = {}; std::set<int> insts, parts, mats; std::set<std::tuple<int, int, int, int>> cell[4]; std::set<std::pair<int, int>> lightMat;
    for (const HeavyDraw &d : *s_hd) { const GpInst &in = s_in[d.inst]; insts.insert(d.inst); parts.insert(d.part); const int m = s_part[d.part].mat; mats.insert(m); const int k = in.pad[0] == 1 ? 4 : d.size < 16 ? 0 : d.size < 32 ? 1 : d.size < 96 ? 2 : 3; ++by[k]; tri[k] += d.tris; ++close[d.far < 300 ? 0 : d.far < 600 ? 1 : d.far < 1200 ? 2 : 3]; for (int c = 0; c < 4; ++c) { const float s = 256 << c; cell[c].insert({ (int)floorf(in.m[0][3] / s), (int)floorf(in.m[1][3] / s), (int)floorf(in.m[2][3] / s), m }); } }
    printf("VITA heavy: %d still draws of %d things, %d different parts, %d materials; radius to 16, 32, 96, more, bundles: %d %d %d %d %d (triangles %d %d %d %d %d); nearer than 300, 600, 1200, more: %d %d %d %d; one a material and cell of 256, 512, 1024, 2048: %d %d %d %d\n", n, (int)insts.size(), (int)parts.size(), (int)mats.size(), by[0], by[1], by[2], by[3], by[4], tri[0], tri[1], tri[2], tri[3], tri[4], close[0], close[1], close[2], close[3], (int)cell[0].size(), (int)cell[1].size(), (int)cell[2].size(), (int)cell[3].size());
    static const int GAP[6] = { 0, 60, 150, 400, 1000, 100000 }; int runs[6] = {}, more[6] = {}; for (int g = 0; g < 6; ++g) { const GpCluster *l = nullptr; for (int i : *s_hw) { const GpCluster &c = s_cl[i]; const int gap = l && l->mat == c.mat && l->base == c.base && c.index >= l->index + l->count ? (int)(c.index - l->index - l->count) / 3 : -1; if (gap >= 0 && gap <= GAP[g]) more[g] += gap; else ++runs[g]; l = &c; } }
    std::set<int> wm; for (int i : *s_hw) wm.insert(s_cl[i].mat); printf("VITA heavy: walls: %d groups of %d materials in sight; draws when gaps up to 0, 60, 150, 400, 1000, any are drawn, too: %d %d %d %d %d %d (triangles more: %d %d %d %d %d %d)\n", (int)s_hw->size(), (int)wm.size(), runs[0], runs[1], runs[2], runs[3], runs[4], runs[5], more[0], more[1], more[2], more[3], more[4], more[5]);
    delete s_hd; delete s_hw; s_hd = nullptr; s_hw = nullptr;
}
