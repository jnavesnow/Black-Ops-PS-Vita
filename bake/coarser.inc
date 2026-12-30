// Part of bake.cpp: coarser levels for the campaign's models that have only one or two of their own (a ship's windows, chains, bulkheads). The points stay as they are: a level is only a shorter list of
// triangles over them, so it costs two bytes a corner, and pictures, colours and bones stay right. One edge after the other shrinks into one of its two ends, the one that changes the shape least first
// (quadrics; what a picture would slide or the light turn counts too). Edges that lie open, or where another material begins, may only shrink along themselves and count three times.
struct CoarsePoint { float p[3], uv[2], n[3]; u8 w[8]; };
struct Quadric { double a[10] = {}; void plane(double x, double y, double z, double d, double w) { const double q[4] = { x, y, z, d }; int k = 0; for (int i = 0; i < 4; ++i) for (int j = i; j < 4; ++j) a[k++] += q[i] * q[j] * w; } void add(const Quadric &o) { for (int i = 0; i < 10; ++i) a[i] += o.a[i]; }
    double at(const float *p) const { const double x = p[0], y = p[1], z = p[2]; return a[0] * x * x + 2 * a[1] * x * y + 2 * a[2] * x * z + 2 * a[3] * x + a[4] * y * y + 2 * a[5] * y * z + 2 * a[6] * y + a[7] * z * z + 2 * a[8] * z + a[9]; } };
struct Coarser // one part of a model
{
    const std::vector<CoarsePoint> &v; std::vector<std::array<int, 3>> t; std::vector<bool> gone; std::vector<int> place; std::vector<std::vector<int>> at, points; /* triangles and points of a place */ std::vector<Quadric> q; std::vector<double> weight; std::vector<u8> edge; /* 1 open, 2 never moves */ int left = 0;
    struct Move { double cost; int from, to; unsigned turn; bool operator<(const Move &o) const { return cost > o.cost; } }; std::priority_queue<Move> next; std::vector<unsigned> turn;
    static V3 sub(const float *a, const float *b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; }
    const float *P(int pl) const { return v[points[pl][0]].p; }
    Coarser(const std::vector<CoarsePoint> &v_, const u16 *ix, int tris) : v(v_)
    {
        std::map<std::array<float, 3>, int> by; place.resize(v.size()); for (size_t i = 0; i < v.size(); ++i) { auto r = by.insert({ { v[i].p[0], v[i].p[1], v[i].p[2] }, (int)by.size() }); place[i] = r.first->second; if (r.second) points.push_back({}); points[place[i]].push_back(i); }
        const int n = points.size(); at.resize(n); q.resize(n); weight.resize(n); edge.assign(n, 0); turn.assign(n, 0); std::map<std::pair<int, int>, int> sides;
        for (int i = 0; i < tris; ++i) { std::array<int, 3> a = { ix[i * 3], ix[i * 3 + 1], ix[i * 3 + 2] }; const int A = place[a[0]], B = place[a[1]], C = place[a[2]]; if (A == B || B == C || A == C) continue; for (int k : { A, B, C }) at[k].push_back(t.size()); t.push_back(a); ++sides[std::minmax(A, B)], ++sides[std::minmax(B, C)], ++sides[std::minmax(A, C)]; }
        gone.assign(t.size(), false); left = t.size();
        for (auto &a : t) { const int pl[3] = { place[a[0]], place[a[1]], place[a[2]] }; const V3 e = sub(v[a[1]].p, v[a[0]].p), g = sub(v[a[2]].p, v[a[0]].p), c = cross(e, g); const double l = sqrt(dot(c, c)); if (l < 1e-9) continue; const V3 u = { float(c.x / l), float(c.y / l), float(c.z / l) }; const double w = l / 2; for (int k : pl) q[k].plane(u.x, u.y, u.z, -(u.x * v[a[0]].p[0] + u.y * v[a[0]].p[1] + u.z * v[a[0]].p[2]), w), weight[k] += w;
            for (int k = 0; k < 3; ++k) { const int x = pl[k], y = pl[(k + 1) % 3], many = sides[std::minmax(x, y)]; if (many == 2) continue; if (many > 2) { edge[x] = edge[y] = 2; continue; } edge[x] |= 1; edge[y] |= 1; const V3 d = sub(P(y), P(x)), m = norm(cross(d, u)); const double f = 9 * dot(d, d); /* three times the way: nine times its square */ for (int k2 : { x, y }) q[k2].plane(m.x, m.y, m.z, -(m.x * P(x)[0] + m.y * P(x)[1] + m.z * P(x)[2]), f), weight[k2] += f / 9; } }
        for (int i = 0; i < n; ++i) moves(i);
    }
    bool open(int a, int b) const { int n = 0; for (int i : at[a]) if (!gone[i]) for (int k = 0; k < 3; ++k) if (place[t[i][k]] == b) ++n; return n == 1; }
    // Where each point of a place goes when it shrinks into another: along a triangle that has both. False: one of them has no such neighbour, a seam would tear.
    bool pairs(int a, int b, std::vector<std::pair<int, int>> &to) const
    {
        to.clear(); for (int i : at[a]) if (!gone[i]) { int x = -1, y = -1; for (int k = 0; k < 3; ++k) { if (place[t[i][k]] == a) x = t[i][k]; if (place[t[i][k]] == b) y = t[i][k]; } if (y < 0) continue; bool had = false; for (auto &p : to) if (p.first == x) { if (p.second != y) return false; had = true; } if (!had) to.push_back({ x, y }); }
        for (int i : at[a]) if (!gone[i]) for (int k = 0; k < 3; ++k) if (place[t[i][k]] == a) { bool had = false; for (auto &p : to) had |= p.first == t[i][k]; if (!had) return false; } return !to.empty();
    }
    double cost(int a, int b) const // how far off it is then, in units of length; negative: not possible
    {
        if (edge[a] == 2 || (edge[a] == 1 && (!edge[b] || !open(a, b)))) return -1; std::vector<std::pair<int, int>> to; if (!pairs(a, b, to)) return -1; Quadric s = q[a]; s.add(q[b]); double off = sqrt(std::max(0.0, s.at(P(b))) / std::max(1e-9, weight[a] + weight[b])), slide = 0;
        std::set<int> na, nb; for (int i : at[a]) if (!gone[i]) for (int k : t[i]) if (place[k] != a) na.insert(place[k]); for (int i : at[b]) if (!gone[i]) for (int k : t[i]) if (place[k] != b) nb.insert(place[k]); int shared = 0; for (int k : na) shared += nb.count(k); if (shared > (open(a, b) ? 1 : 2)) return -1; // two sheets would fold onto each other
        for (int i : at[a]) if (!gone[i]) { const auto &T = t[i]; int k = 0; bool both = false; for (int c = 0; c < 3; ++c) { if (place[T[c]] == a) k = c; both |= place[T[c]] == b; } if (both) continue; const CoarsePoint &x = v[T[k]], &y = v[T[(k + 1) % 3]], &z = v[T[(k + 2) % 3]]; int go = -1; for (auto &p : to) if (p.first == T[k]) go = p.second; const CoarsePoint &g = v[go];
            const V3 e1 = sub(y.p, x.p), e2 = sub(z.p, x.p), was = cross(e1, e2), is = cross(sub(y.p, g.p), sub(z.p, g.p)); const double lw = sqrt(dot(was, was)), li = sqrt(dot(is, is)); if (li < 1e-6 || dot(was, is) < 0.3 * lw * li) return -1; const V3 d = sub(g.p, x.p);
            const double d11 = dot(e1, e1), d12 = dot(e1, e2), d22 = dot(e2, e2), p1 = dot(d, e1), p2 = dot(d, e2), det = d11 * d22 - d12 * d12; if (det > 1e-9) { const double s1 = (d22 * p1 - d12 * p2) / det, s2 = (d11 * p2 - d12 * p1) / det; double uv = 0, size = 0; for (int c = 0; c < 2; ++c) { const double u1 = y.uv[c] - x.uv[c], u2 = z.uv[c] - x.uv[c], w = g.uv[c] - (x.uv[c] + u1 * s1 + u2 * s2); uv += w * w; size += u1 * u1 / std::max(1e-9, d11) + u2 * u2 / std::max(1e-9, d22); } if (size > 1e-12) slide = std::max(slide, sqrt(uv * 2 / size)); } }
        double turned = 0; const V3 way = sub(P(b), P(a)); const double far = sqrt(dot(way, way)); for (auto &p : to) { const CoarsePoint &x = v[p.first], &y = v[p.second]; const double c = x.n[0] * y.n[0] + x.n[1] * y.n[1] + x.n[2] * y.n[2]; double w = 0; for (int i = 0; i < 4; ++i) { double o = x.w[4 + i]; for (int k = 0; k < 4; ++k) if (y.w[k] == x.w[i] && y.w[4 + k]) o -= y.w[4 + k]; w += std::max(0.0, o); } turned = std::max({ turned, (1 - c) * far * 0.15, w / 255 * far * 0.5 }); }
        return std::max({ off, slide * 0.5, turned });
    }
    void moves(int a) { std::set<int> n; for (int i : at[a]) if (!gone[i]) for (int k : t[i]) if (place[k] != a) n.insert(place[k]); double best = 1e30; int to = -1; for (int b : n) { const double c = cost(a, b); if (c >= 0 && c < best) best = c, to = b; } if (to >= 0) next.push({ best, a, to, turn[a] }); }
    void until(double most) // as far as nothing is further off than this
    {
        while (!next.empty() && next.top().cost <= most) { const Move m = next.top(); next.pop(); if (m.turn != turn[m.from]) continue; const int a = m.from, b = m.to; std::vector<std::pair<int, int>> to; if (cost(a, b) < 0 || !pairs(a, b, to)) { ++turn[a]; moves(a); continue; } std::set<int> near; for (int i : at[a]) if (!gone[i]) for (int k : t[i]) near.insert(place[k]);
            for (int i : at[a]) if (!gone[i]) { bool both = false; for (int k : t[i]) both |= place[k] == b; if (both) { gone[i] = true; --left; continue; } for (int &k : t[i]) if (place[k] == a) for (auto &p : to) if (p.first == k) { k = p.second; break; } at[b].push_back(i); } at[a].clear(); q[b].add(q[a]); weight[b] += weight[a]; near.erase(a); ++turn[a]; for (int k : near) ++turn[k], moves(k); }
    }
    std::vector<u16> list() const { std::vector<u16> o; for (size_t i = 0; i < t.size(); ++i) if (!gone[i]) for (int k : t[i]) o.push_back(k); return o; }
};
static int g_coarse[3]; // models that got levels, their triangles, those of the coarsest
static int levelTris(const GpShape &s, int l) { int n = 0; for (int k = 0; k < s.parts[l]; ++k) n += ((const GpPart *)S[GP_PART].b.data())[s.part[l] + k].count / 3; return n; }
static void lighter(GpShape &s) { for (int l = 0; l < 3 && s.dist[l + 1] >= 0;) { if (levelTris(s, l + 1) < levelTris(s, l)) { ++l; continue; } s.dist[l] = s.dist[l + 1]; for (int k = l + 1; k < 4; ++k) { s.dist[k] = k < 3 ? s.dist[k + 1] : -1; s.part[k] = k < 3 ? s.part[k + 1] : s.part[k]; s.parts[k] = k < 3 ? s.parts[k + 1] : 0; } } } // a few of the game's own coarser levels are heavier than the finer one before
// The free places of a model's four levels: where a level begins, nothing is further off than two thirds of a point on the screen.
static void coarser(GpShape &s, std::vector<Coarser> &c, const std::vector<GpPart> &parts, const std::vector<GpSkin> &skins, const std::vector<bool> &solid)
{
    lighter(s); int l = 0; while (l < 4 && s.dist[l] >= 0) ++l; if (!l || l == 4 || c.empty()) return; const float end = s.dist[l - 1], from = l > 1 ? s.dist[l - 2] : 0; int now = 0; for (auto &x : c) now += x.left; if (now < 60) return; const int first = now; bool any = false; Buf &X = S[GP_SINDEX];
    for (float d = std::max(from * 1.4f, 200.0f); d < end * 0.8f && l < 4; d *= 1.35f)
    {
        int n = 0; for (auto &x : c) x.until(d * 0.67 / 640), n += x.left; if (n > now * (l == 3 ? 0.45f : 0.62f) && !(d * 1.35f >= end * 0.8f && n < now * 0.75f)) continue; now = n; s.dist[l - 1] = d; s.dist[l] = end; s.part[l] = S[GP_PART].count; s.parts[l] = 0;
        for (size_t k = 0; k < c.size(); ++k) { const std::vector<u16> ix = c[k].list(); if (ix.empty()) continue; GpPart p = parts[k]; p.index = X.b.size() / 2; p.count = ix.size(); X.raw(ix.data(), ix.size() * 2); if (solid[k]) inOrder((u16 *)X.b.data() + p.index, p.count); X.align(4); S[GP_PART].add(p); ++s.parts[l]; if (s.moves) S[GP_SKIN].add(skins[k]); }
        ++l; any = true; if (now < 24) break;
    }
    if (any) ++g_coarse[0], g_coarse[1] += first, g_coarse[2] += now;
}
