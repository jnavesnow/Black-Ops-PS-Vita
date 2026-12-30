// Still models for a view that sees much (Five's war room: 242,000 triangles and 2450 draws a picture). Two things, both done here so that the Vita has nothing to work out:
// coarser() gives each model up to four levels: triangles go as long as nothing moves by more than PX of a pixel at the distance where the level begins (quadrics over place, picture place and normal; points only fall
// onto their neighbours, so all levels share the finest one's points and cost corners alone).
// merge() puts small things that stand together into one model with one part a material, from NEAR on; closer than that they are drawn one by one as before. A bundle is a GpInst with pad[0] = 1, its things follow it, pad[1] + 256 * pad[2] of them.
enum { DIM = 8 }; typedef std::array<double, DIM> P8;
struct Quad8 { double a[DIM * (DIM + 1) / 2] = {}, b[DIM] = {}, c = 0, w = 0; void add(const Quad8 &o) { for (int i = 0; i < DIM * (DIM + 1) / 2; ++i) a[i] += o.a[i]; for (int i = 0; i < DIM; ++i) b[i] += o.b[i]; c += o.c; w += o.w; } };
static double at8(const Quad8 &q, const P8 &x) { double e = q.c; int k = 0; for (int i = 0; i < DIM; ++i) { e += 2 * q.b[i] * x[i]; for (int j = 0; j <= i; ++j, ++k) e += (i == j ? 1 : 2) * q.a[k] * x[i] * x[j]; } return e; }
static double dot8(const P8 &a, const P8 &b) { double s = 0; for (int i = 0; i < DIM; ++i) s += a[i] * b[i]; return s; }
static Quad8 face8(const P8 &p, const P8 &q, const P8 &r, double w)
{
    P8 e, f; for (int i = 0; i < DIM; ++i) e[i] = q[i] - p[i], f[i] = r[i] - p[i]; double l = sqrt(dot8(e, e)); Quad8 o; if (l < 1e-9) return o; for (double &x : e) x /= l; const double d = dot8(e, f); for (int i = 0; i < DIM; ++i) f[i] -= d * e[i]; l = sqrt(dot8(f, f)); if (l < 1e-9) return o; for (double &x : f) x /= l;
    const double pe = dot8(p, e), pf = dot8(p, f); int k = 0; for (int i = 0; i < DIM; ++i) { for (int j = 0; j <= i; ++j, ++k) o.a[k] = w * ((i == j) - e[i] * e[j] - f[i] * f[j]); o.b[i] = w * (pe * e[i] + pf * f[i] - p[i]); } o.c = w * (dot8(p, p) - pe * pe - pf * pf); o.w = w; return o;
}
// The triangles that are left when nothing may move farther than err (units); V: the points' places (0..2), picture places (3, 4, in units) and normals (5..7, scaled so that they count).
static std::vector<u32> fewer(const std::vector<P8> &V, std::vector<u32> I, double err, bool loose) // loose: a thing of a few pixels, seams in its picture do not matter
{
    const int nv = V.size(); std::vector<int> pos(nv); std::map<std::array<double, 3>, int> by; for (int i = 0; i < nv; ++i) pos[i] = by.emplace(std::array<double, 3>{ V[i][0], V[i][1], V[i][2] }, (int)by.size()).first->second; const int np = by.size();
    struct Tri3 { int v[3]; bool gone; }; std::vector<Tri3> T; for (size_t i = 0; i + 2 < I.size(); i += 3) if (pos[I[i]] != pos[I[i + 1]] && pos[I[i + 1]] != pos[I[i + 2]] && pos[I[i]] != pos[I[i + 2]]) T.push_back({ { (int)I[i], (int)I[i + 1], (int)I[i + 2] }, false });
    std::vector<std::vector<int>> at(np); for (size_t t = 0; t < T.size(); ++t) for (int v : T[t].v) at[pos[v]].push_back(t); std::vector<Quad8> Q(nv); std::map<std::pair<int, int>, int> edge; auto key = [&](int a, int b) { a = pos[a]; b = pos[b]; return std::make_pair(std::min(a, b), std::max(a, b)); };
    auto P = [&](int v) { return V3{ (float)V[v][0], (float)V[v][1], (float)V[v][2] }; }; auto cross3 = [](V3 a, V3 b) { return V3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }; auto len = [](V3 a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }; auto dotv = [](V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
    for (auto &t : T) { const double w = len(cross3(P(t.v[1]) - P(t.v[0]), P(t.v[2]) - P(t.v[0]))) / 2 + 1e-9; const Quad8 q = face8(V[t.v[0]], V[t.v[1]], V[t.v[2]], w); for (int v : t.v) Q[v].add(q); for (int k = 0; k < 3; ++k) ++edge[key(t.v[k], t.v[(k + 1) % 3])]; }
    for (auto &t : T) { const V3 n0 = cross3(P(t.v[1]) - P(t.v[0]), P(t.v[2]) - P(t.v[0])); const float l0 = len(n0); if (l0 < 1e-9f) continue; for (int k = 0; k < 3; ++k) { const int a = t.v[k], b = t.v[(k + 1) % 3]; if (edge[key(a, b)] != 1) continue; // an open rim: it may not wander inwards
            const V3 e = P(b) - P(a), n = cross3(e, n0); const float l = len(n); if (l < 1e-9f) continue; const double m[3] = { n.x / l, n.y / l, n.z / l }, d = -(m[0] * V[a][0] + m[1] * V[a][1] + m[2] * V[a][2]), w = 4 * (double)dotv(e, e); Quad8 q; int h = 0; for (int i = 0; i < DIM; ++i) for (int j = 0; j <= i; ++j, ++h) if (i < 3) q.a[h] = w * m[i] * m[j]; for (int i = 0; i < 3; ++i) q.b[i] = w * m[i] * d; q.c = w * d * d; Q[a].add(q); Q[b].add(q); } }
    std::vector<std::vector<int>> wedge(np); for (int i = 0; i < nv; ++i) wedge[pos[i]].push_back(i); std::vector<int> turn(np, 0); std::vector<char> dead(np, 0); struct Way { double e; int u, v, tu, tv; bool operator<(const Way &o) const { return e > o.e; } }; std::priority_queue<Way> H;
    // u falls onto v: each of u's points needs a point of v's it shares a triangle with
    auto way = [&](int u, int v, std::vector<std::pair<int, int>> *to) -> double { double e = 0, w = 0; for (int t : at[u]) { if (T[t].gone) continue; int a = -1, b = -1; for (int x : T[t].v) if (pos[x] == u) a = x; else if (pos[x] == v) b = x; if (a < 0 || b < 0) continue; if (to) { bool had = false; for (auto &p : *to) had |= p.first == a; if (!had) to->push_back({ a, b }); } }
        std::vector<std::pair<int, int>> own, &m = to ? *to : own; if (!to) for (int t : at[u]) { if (T[t].gone) continue; int a = -1, b = -1; for (int x : T[t].v) if (pos[x] == u) a = x; else if (pos[x] == v) b = x; if (a < 0 || b < 0) continue; bool had = false; for (auto &p : m) had |= p.first == a; if (!had) m.push_back({ a, b }); }
        for (int t : at[u]) if (!T[t].gone) for (int x : T[t].v) if (pos[x] == u) { bool had = false; for (auto &p : m) had |= p.first == x; if (had) continue; if (!loose) return 1e30; int b = wedge[v][0]; double d = 1e30; for (int y : wedge[v]) { double z = 0; for (int i = 3; i < DIM; ++i) z += (V[y][i] - V[x][i]) * (V[y][i] - V[x][i]); if (z < d) d = z, b = y; } m.push_back({ x, b }); } for (auto &p : m) { Quad8 q = Q[p.first]; q.add(Q[p.second]); e += std::max(0.0, at8(q, V[p.second])); w += q.w; } return w > 0 ? e / w : 1e30; };
    auto push = [&](int u, int v) { const double e = way(u, v, nullptr); if (e <= err * err) H.push({ e, u, v, turn[u], turn[v] }); }; for (auto &e : edge) push(e.first.first, e.first.second), push(e.first.second, e.first.first);
    while (!H.empty())
    {
        const Way h = H.top(); H.pop(); if (dead[h.u] || dead[h.v] || turn[h.u] != h.tu || turn[h.v] != h.tv) continue; std::vector<std::pair<int, int>> to; if (way(h.u, h.v, &to) > err * err) continue; bool bad = false; const V3 nv3 = P(wedge[h.v][0]);
        for (int t : at[h.u]) { if (T[t].gone || bad) continue; V3 p[3], q[3]; bool both = false; for (int k = 0; k < 3; ++k) { p[k] = q[k] = P(T[t].v[k]); both |= pos[T[t].v[k]] == h.v; if (pos[T[t].v[k]] == h.u) q[k] = nv3; } if (both) continue; const V3 a = cross3(p[1] - p[0], p[2] - p[0]), b = cross3(q[1] - q[0], q[2] - q[0]); const float la = len(a), lb = len(b); if (lb < 1e-6f || dotv(a, b) < 0.25f * la * lb) bad = true; }
        if (bad) continue; for (auto &p : to) Q[p.second].add(Q[p.first]); std::set<int> round;
        for (int t : at[h.u]) { if (T[t].gone) continue; bool both = false; for (int x : T[t].v) both |= pos[x] == h.v; if (both) { T[t].gone = true; continue; } for (int &x : T[t].v) if (pos[x] == h.u) for (auto &p : to) if (p.first == x) { x = p.second; break; } at[h.v].push_back(t); }
        dead[h.u] = 1; ++turn[h.v]; for (int t : at[h.v]) if (!T[t].gone) for (int x : T[t].v) if (pos[x] != h.v) round.insert(pos[x]); for (int x : round) push(h.v, x), push(x, h.v);
    }
    std::vector<u32> o; for (auto &t : T) if (!t.gone) for (int v : t.v) o.push_back(v); return o;
}
static const float PX = 0.9f, UNIT = 2 * 0.849f / 960, NEAR = 300, SMALL = 32, CELL = 256; static const float FROM[6] = { 0, NEAR, 600, 1200, 2400, 4800 }; // where a level may begin; UNIT: how large a pixel is at distance 1
struct Piece { u32 mat, base; std::vector<u32> i; }; typedef std::vector<Piece> Level; static std::map<int, std::array<Level, 6>> g_level; static std::map<int, float> g_end;
static int trisOf(const Level &l) { int n = 0; for (auto &p : l) n += p.i.size() / 3; return n; }
static GpShape &shapeAt(int i) { return ((GpShape *)S[GP_SHAPE].b.data())[i]; }
static void levels(int si, std::array<Level, 6> &out, float &end)
{
    const GpShape s = shapeAt(si); const GpPart *PT = (const GpPart *)S[GP_PART].b.data(); const u16 *X = (const u16 *)S[GP_SINDEX].b.data(); end = -1; for (int l = 0; l < 4 && s.dist[l] >= 0; ++l) end = s.dist[l];
    for (int k = 0; k < 6; ++k)
    {
        int l = 0; while (l < 4 && s.dist[l] >= 0 && FROM[k] >= s.dist[l]) ++l; if (l == 4 || s.dist[l] < 0) continue;
        for (int q = 0; q < s.parts[l]; ++q)
        {
            const GpPart &p = PT[s.part[l] + q]; Piece o = { p.mat, p.base, {} }; int most = 0; for (int i = 0; i < p.count; ++i) o.i.push_back(X[p.index + i]), most = std::max<int>(most, X[p.index + i]); if (k && p.count > 12)
            {
                const GpSVert *v = (const GpSVert *)&S[GP_SVERT].b[p.base]; const bool loose = s.radius < 10 * UNIT * FROM[k]; const double err = (loose ? 1.3 : PX) * UNIT * FROM[k]; double a3 = 0, a2 = 0; std::vector<P8> V(most + 1); const float uv = g_mats[p.mat].uv; for (int i = 0; i <= most; ++i) { for (int e = 0; e < 3; ++e) V[i][e] = v[i].p[e] * (double)s.scale, V[i][5 + e] = v[i].n[e] / 127.0 * err * (loose ? 0.6 : 1.2); for (int e = 0; e < 2; ++e) V[i][3 + e] = v[i].uv[e] * (double)uv; }
                for (int i = 0; i + 2 < p.count; i += 3) { const P8 &a = V[o.i[i]], &b = V[o.i[i + 1]], &c = V[o.i[i + 2]]; const double x[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, y[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] }, n[3] = { x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0] }; a3 += sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); a2 += fabs((b[3] - a[3]) * (c[4] - a[4]) - (b[4] - a[4]) * (c[3] - a[3])); }
                const double size = a2 > 1e-12 ? sqrt(a3 / a2) * (loose ? 0.1 : 0.4) : 0; for (auto &x : V) x[3] *= size, x[4] *= size; o.i = fewer(V, o.i, err, loose);
            }
            if (k && !o.i.empty()) // a part (a label, a row of knobs) of which nothing is left but a few pixels: one draw less
            {
                const GpSVert *v = (const GpSVert *)&S[GP_SVERT].b[p.base]; double a = 0; for (size_t i = 0; i + 2 < o.i.size(); i += 3) { double x[3], y[3]; for (int e = 0; e < 3; ++e) x[e] = (v[o.i[i + 1]].p[e] - v[o.i[i]].p[e]) * (double)s.scale, y[e] = (v[o.i[i + 2]].p[e] - v[o.i[i]].p[e]) * (double)s.scale; const double n[3] = { x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0] }; a += sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) / 2; }
                a /= UNIT * FROM[k] * UNIT * FROM[k]; /* in pixels, both sides */ static const double least = getenv("LEAST") ? atof(getenv("LEAST")) : 30; if (a < least && s.parts[l] > 1) o.i.clear();
            }
            if (!o.i.empty()) out[k].push_back(std::move(o));
        }
    }
}
static int partOf(const Piece &p, std::vector<u16> &ix) { GpPart q = {}; q.mat = p.mat; q.base = p.base; Buf &X = S[GP_SINDEX]; q.index = X.b.size() / 2; q.count = ix.size(); X.raw(ix.data(), ix.size() * 2); if (g_mats[p.mat].sort < 10) inOrder((u16 *)X.b.data() + q.index, q.count); X.align(4); return S[GP_PART].add(q); }
static void coarser()
{
    const int n = S[GP_SHAPE].count; std::vector<int> all; for (int i = 0; i < n; ++i) if (!shapeAt(i).moves) all.push_back(i); std::vector<std::array<Level, 6>> L(all.size()); std::vector<float> E(all.size()); parallel(all.size(), [&](int i) { levels(all[i], L[i], E[i]); }); double was = 0, is = 0; int more = 0; const size_t x0 = S[GP_SINDEX].b.size();
    for (size_t a = 0; a < all.size(); ++a)
    {
        std::array<Level, 6> &l = L[a]; int t[6]; for (int k = 0; k < 6; ++k) t[k] = trisOf(l[k]); int best[3] = { 0, 0, 0 }; double least = 1e30; // up to three places where a coarser one begins
        for (int i = 0; i < 6; ++i) for (int j = i; j < 6; ++j) for (int k = j; k < 6; ++k) { double c = 0; for (int d = 0; d < 6; ++d) if (!l[d].empty()) c += t[d >= k ? k : d >= j ? j : d >= i ? i : 0]; c += 0.02 * t[0] * ((i > 0) + (j > i) + (k > j)); if (c < least) least = c, best[0] = i, best[1] = j, best[2] = k; }
        std::vector<int> use = { 0 }; for (int b : best) if (b > use.back() && !l[b].empty()) use.push_back(b); GpShape s = shapeAt(all[a]); for (int d = 0; d < 6; ++d) { int q = 0; while (q < 4 && s.dist[q] >= 0 && FROM[d] >= s.dist[q]) ++q; if (q < 4 && s.dist[q] >= 0) for (int p = 0; p < s.parts[q]; ++p) was += ((GpPart *)S[GP_PART].b.data())[s.part[q] + p].count / 3; if (!l[d].empty()) { int u = 0; for (int x : use) if (x <= d) u = x; is += t[u]; } }
        for (int k = 0; k < 4; ++k) { if (k >= (int)use.size()) { s.dist[k] = -1; s.parts[k] = 0; continue; } s.dist[k] = k + 1 < (int)use.size() ? FROM[use[k + 1]] : E[a]; if (!k) continue; s.part[k] = S[GP_PART].count; s.parts[k] = 0; for (Piece &p : l[use[k]]) { std::vector<u16> ix(p.i.begin(), p.i.end()); partOf(p, ix); ++s.parts[k]; ++more; } } shapeAt(all[a]) = s; g_end[all[a]] = E[a]; g_level[all[a]] = std::move(l);
    }
    printf("coarser still models: %zu, triangles at six distances %.0f -> %.0f thousand, %d parts more, %.1f MB of corners more\n", all.size(), was / 1000, is / 1000, more, (S[GP_SINDEX].b.size() - x0) / 1048576.0);
}
static void merge(std::vector<GpInst> &I)
{
    std::map<std::array<int, 7>, std::vector<int>> cells; auto big = [](const GpInst &o) { return sqrtf(o.m[0][0] * o.m[0][0] + o.m[1][0] * o.m[1][0] + o.m[2][0] * o.m[2][0]); };
    for (size_t i = 0; i < I.size(); ++i) { const GpInst &o = I[i]; const GpShape &s = shapeAt(o.shape); if (!g_level.count(o.shape) || s.radius * big(o) > SMALL || trisOf(g_level[o.shape][1]) > 165) continue; /* many triangles: their points cost more memory than their draws cost time */ bool late = false; for (auto &l : g_level[o.shape]) for (auto &p : l) late |= g_mats[p.mat].sort >= 10; for (int p = 0; p < s.parts[0]; ++p) late |= g_mats[((GpPart *)S[GP_PART].b.data())[s.part[0] + p].mat].sort >= 10; if (late) continue;
        cells[{ (int)floorf(o.m[0][3] / CELL), (int)floorf(o.m[1][3] / CELL), (int)floorf(o.m[2][3] / CELL), o.mask, o.light, (int)o.cull, 0 }].push_back(i); }
    std::vector<char> in(I.size(), 0); std::vector<GpInst> out; int bundles = 0, things = 0, parts = 0, tris[3] = {}; std::map<int, int> who; const size_t v0 = S[GP_SVERT].b.size(), x0 = S[GP_SINDEX].b.size();
    for (auto &c : cells) for (std::vector<int> left = c.second; left.size() > 1;)
    {
        const GpInst &f = I[left[0]]; std::vector<int> g, rest; for (int i : left) { const GpInst &o = I[i]; bool same = g.size() < 200; if (o.light) { float d = 0; for (int k = 0; k < 3; ++k) d += o.ldir[k] * f.ldir[k]; same &= d > 0.93f && fabsf(o.lpow - f.lpow) <= 0.25f * std::max(o.lpow, f.lpow); for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) same &= abs(o.cube[s][k] - f.cube[s][k]) <= 6 + f.cube[s][k] / 5; } (same ? g : rest).push_back(i); }
        left = rest; if (g.size() < 2) continue; GpInst b = f; memset(b.m, 0, sizeof b.m); for (int k = 0; k < 3; ++k) { b.m[k][k] = 1; b.lo[k] = 1e9f; b.hi[k] = -1e9f; } float end = 0; int sum[6][3] = {}; float dir[3] = {}, pow = 0; for (int i : g) { const GpInst &o = I[i]; end = std::max(end, g_end[o.shape]); for (int k = 0; k < 3; ++k) b.lo[k] = std::min(b.lo[k], o.lo[k]), b.hi[k] = std::max(b.hi[k], o.hi[k]), dir[k] += o.ldir[k]; pow += o.lpow; for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) sum[s][k] += o.cube[s][k]; }
        const float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]); for (int k = 0; k < 3; ++k) b.m[k][3] = (b.lo[k] + b.hi[k]) / 2, b.ldir[k] = dl > 0 ? dir[k] / dl : 0; b.lpow = pow / g.size(); float top[3] = { 1, 1, 1 }, half = 1; for (int k = 0; k < 3; ++k) half = std::max(half, (b.hi[k] - b.lo[k]) / 2 + 4);
        if (b.light) { for (int s = 0; s < 6; ++s) for (int k = 0; k < 3; ++k) b.cube[s][k] = sum[s][k] / g.size(); } else { for (int k = 0; k < 3; ++k) { for (int i : g) for (int s = 0; s < 6; ++s) top[k] = std::max(top[k], (float)I[i].cube[s][k]); for (int s = 0; s < 6; ++s) b.cube[s][k] = top[k]; } } // no lamp: each thing's own light goes into its points
        GpShape s = {}; s.bones = 1; s.scale = half / 32000; s.radius = half * 1.733f; s.name = name("bundle"); s.dist[0] = NEAR; s.part[0] = S[GP_PART].count; static const int AT[3] = { 1, 3, 4 }; int l = 1; // from 300, 1200 and 2400 on
        std::map<u32, std::vector<GpSVert>> points; std::map<u32, std::map<std::array<u32, 3>, u16>> had; std::vector<std::map<u32, std::vector<u16>>> corners; // all levels share a material's points
        for (int a = 0; a < 3; ++a)
        {
            if (end <= FROM[AT[a]]) break; corners.emplace_back();
            for (int i : g)
            {
                const GpInst &o = I[i]; const GpShape t = shapeAt(o.shape); const float z = big(o); if (s.name && t.radius * z < 0.75f * UNIT * FROM[AT[a]]) continue; /* not even two pixels wide */ for (const Piece &p : g_level[o.shape][AT[a]])
                {
                    auto &pt = points[p.mat]; auto &to = had[p.mat]; auto &ix = corners.back()[p.mat]; if (pt.size() + p.i.size() > 65000 || ix.size() + p.i.size() > 65000) continue; for (u32 x : p.i)
                    {
                        auto r = to.emplace(std::array<u32, 3>{ (u32)i, p.base, x }, (u16)pt.size()); if (r.second) { const GpSVert &v = ((const GpSVert *)&S[GP_SVERT].b[p.base])[x]; GpSVert q = v; float n[3], nn = 0, w[3]; for (int k = 0; k < 3; ++k) w[k] = v.p[k] * t.scale + t.org[k]; for (int k = 0; k < 3; ++k) { const float at = o.m[k][0] * w[0] + o.m[k][1] * w[1] + o.m[k][2] * w[2] + o.m[k][3]; q.p[k] = lrintf(std::max(-32700.0f, std::min(32700.0f, (at - b.m[k][3]) / s.scale))); n[k] = (o.m[k][0] * v.n[0] + o.m[k][1] * v.n[1] + o.m[k][2] * v.n[2]) / z; nn += n[k] * n[k]; } nn = nn > 0 ? 1 / sqrtf(nn) : 0;
                            for (int k = 0; k < 3; ++k) n[k] *= nn, q.n[k] = lrintf(n[k] * 127); if (!b.light) for (int k = 0; k < 3; ++k) { float L = 0; for (int e = 0; e < 3; ++e) L += n[e] * n[e] * o.cube[e * 2 + (n[e] <= 0)][k]; q.c[k] = std::min(255l, lrintf(v.c[k] * L / top[k])); } pt.push_back(q); }
                        ix.push_back(r.first->second);
                    }
                }
            }
        }
        std::map<u32, u32> base; for (auto &m : points) { S[GP_SVERT].align(4); base[m.first] = S[GP_SVERT].b.size(); for (auto &v : m.second) S[GP_SVERT].add(v); }
        for (size_t a = 0; a < corners.size(); ++a) { s.part[l] = S[GP_PART].count; for (auto &m : corners[a]) { if (m.second.empty()) continue; Piece p = { m.first, base[m.first], {} }; partOf(p, m.second); ++s.parts[l]; ++parts; tris[a] += m.second.size() / 3; } s.dist[l - 1] = FROM[AT[a]]; s.dist[l] = end; ++l; }
        for (int k = l; k < 4; ++k) s.dist[k] = -1; if (l == 1) continue; b.shape = S[GP_SHAPE].add(s); b.pad[0] = 1; b.pad[1] = g.size(); b.pad[2] = g.size() >> 8; out.push_back(b); for (int i : g) in[i] = 1, out.push_back(I[i]); ++bundles; things += g.size(); for (int i : g) ++who[I[i].shape];
    }
    for (size_t i = 0; i < I.size(); ++i) if (!in[i]) out.push_back(I[i]); I = out; if (getenv("SAY")) { std::vector<std::pair<int, int>> w; for (auto &x : who) w.push_back({ trisOf(g_level[x.first][1]) * x.second, x.first }); std::sort(w.rbegin(), w.rend()); for (size_t i = 0; i < 25 && i < w.size(); ++i) { auto &l = g_level[w[i].second]; printf("  %6d triangles in bundles: %3d x %s, radius %.1f: %d %d %d %d %d %d\n", w[i].first, who[w[i].second], (const char *)&S[GP_NAMES].b[shapeAt(w[i].second).name], shapeAt(w[i].second).radius, trisOf(l[0]), trisOf(l[1]), trisOf(l[2]), trisOf(l[3]), trisOf(l[4]), trisOf(l[5])); } }
    printf("small things in bundles: %d in %d, %d + %d + %d thousand triangles, %d parts, %.1f MB of points, %.1f MB of corners\n", things, bundles, tris[0] / 1000, tris[1] / 1000, tris[2] / 1000, parts, (S[GP_SVERT].b.size() - v0) / 1048576.0, (S[GP_SINDEX].b.size() - x0) / 1048576.0);
}
