// bake/tex.h: the PC's pictures (images/*.iwi in main/*.iwd) and the Vita's (swizzled UBC blocks).
#pragma once
#include "zone.h"
#include <zlib.h>
#include <dirent.h>
#include <thread>
#include <atomic>
struct Zip { std::string path; u32 at, csize, size, method; };
static std::unordered_map<std::string, Zip> g_zip;
static std::string lower(std::string s) { for (auto &c : s) c = tolower(c); return s; }
static void zipAdd(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return; fseek(f, 0, SEEK_END); long n = ftell(f), t = std::min<long>(n, 66000); std::vector<u8> b(t); fseek(f, n - t, SEEK_SET); if (fread(b.data(), 1, t, f) != (size_t)t) exit(1);
    long e = t - 22; while (e >= 0 && memcmp(&b[e], "PK\5\6", 4)) --e; if (e < 0) { fclose(f); return; } u32 size, at; memcpy(&size, &b[e + 12], 4); memcpy(&at, &b[e + 16], 4);
    std::vector<u8> d(size); fseek(f, at, SEEK_SET); if (fread(d.data(), 1, size, f) != size) exit(1); fclose(f);
    for (u32 p = 0; p + 46 <= size && !memcmp(&d[p], "PK\1\2", 4);) { u16 m, nl, xl, cl; u32 cs, us, lo; memcpy(&m, &d[p + 10], 2); memcpy(&cs, &d[p + 20], 4); memcpy(&us, &d[p + 24], 4); memcpy(&nl, &d[p + 28], 2); memcpy(&xl, &d[p + 30], 2); memcpy(&cl, &d[p + 32], 2); memcpy(&lo, &d[p + 42], 4);
        g_zip[lower(std::string((char *)&d[p + 46], nl))] = { path, lo, cs, us, m }; p += 46 + nl + xl + cl; }
}
static void zipAll(const std::string &dir) { std::vector<std::string> v; if (DIR *d = opendir(dir.c_str())) { while (dirent *e = readdir(d)) { std::string s = e->d_name; if (s.size() > 4 && s.substr(s.size() - 4) == ".iwd") v.push_back(s); } closedir(d); } std::sort(v.begin(), v.end()); for (auto &s : v) zipAdd(dir + "/" + s); }
static bool zipRead(const std::string &name, std::vector<u8> &out) {
    auto i = g_zip.find(lower(name)); if (i == g_zip.end()) return false; const Zip &z = i->second; FILE *f = fopen(z.path.c_str(), "rb"); u8 h[30]; fseek(f, z.at, SEEK_SET); if (fread(h, 1, 30, f) != 30) exit(1); u16 nl, xl; memcpy(&nl, h + 26, 2); memcpy(&xl, h + 28, 2); fseek(f, nl + xl, SEEK_CUR);
    std::vector<u8> c(z.csize); if (fread(c.data(), 1, z.csize, f) != z.csize) exit(1); fclose(f); if (!z.method) { out = c; return true; } out.resize(z.size); z_stream s = {}; inflateInit2(&s, -15); s.next_in = c.data(); s.avail_in = z.csize; s.next_out = out.data(); s.avail_out = z.size; int r = inflate(&s, Z_FINISH); inflateEnd(&s); return r == Z_STREAM_END;
}
struct Pix { int w = 0, h = 0; std::vector<u8> p; u8 *at(int x, int y) { return &p[(y * w + x) * 4]; } void size(int a, int b) { w = a; h = b; p.assign(a * b * 4, 255); } };
static void colors(const u8 *b, u8 c[4][4], bool three) {
    u16 a, d; memcpy(&a, b, 2); memcpy(&d, b + 2, 2); const u16 q[2] = { a, d }; for (int j = 0; j < 2; ++j) { int r = q[j] >> 11, g = q[j] >> 5 & 63, l = q[j] & 31; c[j][0] = r << 3 | r >> 2; c[j][1] = g << 2 | g >> 4; c[j][2] = l << 3 | l >> 2; c[j][3] = 255; }
    if (three && a <= d) { for (int k = 0; k < 3; ++k) c[2][k] = (c[0][k] + c[1][k]) / 2, c[3][k] = 0; c[2][3] = 255; c[3][3] = 0; } else { for (int k = 0; k < 3; ++k) c[2][k] = (2 * c[0][k] + c[1][k]) / 3, c[3][k] = (c[0][k] + 2 * c[1][k]) / 3; c[2][3] = c[3][3] = 255; }
}
static void undxt(const u8 *s, int fmt, Pix &o) { // fmt 11 DXT1, 12 DXT3, 13 DXT5
    const int bw = std::max(1, (o.w + 3) / 4), bh = std::max(1, (o.h + 3) / 4);
    for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) { u8 al[16]; memset(al, 255, 16);
        if (fmt == 12) { for (int i = 0; i < 16; ++i) al[i] = (s[i / 2] >> (i & 1) * 4 & 15) * 17; s += 8; }
        if (fmt == 13) { int a = s[0], b = s[1]; u8 t[8] = { (u8)a, (u8)b }; if (a > b) for (int i = 1; i < 7; ++i) t[i + 1] = ((7 - i) * a + i * b) / 7; else { for (int i = 1; i < 5; ++i) t[i + 1] = ((5 - i) * a + i * b) / 5; t[6] = 0; t[7] = 255; } u64 q = 0; memcpy(&q, s + 2, 6); for (int i = 0; i < 16; ++i) al[i] = t[q >> 3 * i & 7]; s += 8; }
        u8 c[4][4]; colors(s, c, fmt == 11); u32 q; memcpy(&q, s + 4, 4); s += 8;
        for (int i = 0; i < 16; ++i) { int X = x * 4 + (i & 3), Y = y * 4 + i / 4; if (X < o.w && Y < o.h) { u8 *d = o.at(X, Y); memcpy(d, c[q >> 2 * i & 3], 4); if (fmt != 11) d[3] = al[i]; } } }
}
static int levelBytes(int fmt, int w, int h) { int b = std::max(1, (w + 3) / 4) * std::max(1, (h + 3) / 4); switch (fmt) { case 11: return b * 8; case 12: case 13: return b * 16; case 1: return w * h * 4; case 2: return w * h * 3; case 3: return w * h * 2; default: return w * h; } }
static void unpack(const u8 *s, int fmt, Pix &o) { if (fmt >= 11) return undxt(s, fmt, o); for (int i = 0; i < o.w * o.h; ++i) { u8 *d = &o.p[i * 4]; switch (fmt) { case 1: d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3]; s += 4; break; case 2: d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; s += 3; break; case 3: d[0] = d[1] = d[2] = s[0]; d[3] = s[1]; s += 2; break; case 4: d[0] = d[1] = d[2] = *s++; break; default: d[0] = d[1] = d[2] = 255; d[3] = *s++; } } }
// A picture with its smaller levels, the first at most cap wide and high.
struct Picture { bool ok = false, cube = false; int fmt = 0, fullW = 0, fullH = 0; std::vector<Pix> l; };
static Pix halve(Pix &a) { Pix o; o.size(std::max(1, a.w / 2), std::max(1, a.h / 2)); for (int y = 0; y < o.h; ++y) for (int x = 0; x < o.w; ++x) for (int k = 0; k < 4; ++k) { int s = 0; for (int j = 0; j < 4; ++j) s += a.at(std::min(a.w - 1, x * 2 + (j & 1)), std::min(a.h - 1, y * 2 + j / 2))[k]; o.at(x, y)[k] = (s + 2) / 4; } return o; }
std::vector<u8> waveletLevel(const u8 *data, int w, int h, int channels, int level); // bake/wavelet.sh
static Picture picture(Image *im, int cap, int face = 0) {
    Picture o; std::vector<u8> d; std::string n = im->name; const u8 *s = nullptr; size_t total = 0; int w = 0, h = 0; bool nomip = false; int faces = 1;
    if (im->load && im->load->size > 0) { u32 f = im->load->format; o.fmt = f == 0x31545844 ? 11 : f == 0x33545844 ? 12 : f == 0x35545844 ? 13 : f == 21 || f == 22 ? 1 : f == 50 ? 4 : f == 28 ? 5 : 0; if (!o.fmt) return o; w = im->w; h = im->h; o.l.emplace_back(); o.l[0].size(w, h); faces = im->mapType == 5 ? 6 : 1; unpack(im->load->data + im->load->size / faces * face, o.fmt, o.l[0]); }
    else { if (n[0] == '~' || true) if (!zipRead("images/" + n + ".iwi", d)) return o; if (d.size() < 48 || memcmp(d.data(), "IWi", 3)) return o; o.fmt = d[4]; u8 fl = d[5]; u16 q[3]; memcpy(q, &d[6], 6); w = q[0]; h = q[1]; nomip = fl & 2; o.cube = fl & 4; faces = o.cube ? 6 : 1; s = d.data(); total = d.size();
        if (o.fmt >= 6 && o.fmt <= 10) { const int ch = o.fmt == 6 ? 4 : o.fmt == 7 ? 3 : o.fmt == 8 ? 2 : 1; int k = 0; while ((w >> k) > cap || (h >> k) > cap) ++k; o.l.emplace_back(); o.l[0].size(std::max(1, w >> k), std::max(1, h >> k)); std::vector<u8> v = waveletLevel(s + 48, w, h, ch, k); unpack(v.data(), ch >= 3 ? 1 : ch == 2 ? 3 : o.fmt == 9 ? 4 : 5, o.l[0]); o.fmt = ch >= 3 ? 1 : 4; o.fullW = w; o.fullH = h; o.ok = true; return o; }
        size_t end = total; int k = 0; for (;; ++k) { int lw = std::max(1, w >> k), lh = std::max(1, h >> k); size_t b = (size_t)levelBytes(o.fmt, lw, lh) * faces; if (end < 48 + b) break; end -= b; if ((lw <= cap && lh <= cap) || nomip) { Pix p; p.size(lw, lh); unpack(s + end + b / faces * face, o.fmt, p); o.l.push_back(std::move(p)); } if (nomip || (lw == 1 && lh == 1)) break; } }
    o.fullW = w; o.fullH = h; if (o.l.empty()) return o; while (o.l[0].w > cap || o.l[0].h > cap) { Pix p = halve(o.l[0]); o.l.assign(1, p); } o.ok = true; return o;
}
static unsigned to565(const float c[3]) { int q[3]; const int m[3] = { 31, 63, 31 }; for (int k = 0; k < 3; ++k) { q[k] = (int)(c[k] / 255 * m[k] + 0.5f); q[k] = std::min(m[k], std::max(0, q[k])); } return q[0] << 11 | q[1] << 5 | q[2]; }
static float fit(const u8 px[16][4], unsigned a, unsigned b, u32 &bits, const float w[3]) { u8 q[8] = { (u8)a, (u8)(a >> 8), (u8)b, (u8)(b >> 8) }, c[4][4]; colors(q, c, false); float e = 0; bits = 0; for (int i = 0; i < 16; ++i) { float bd = 1e30f; int best = 0; for (int j = 0; j < 4; ++j) { float d = 0; for (int k = 0; k < 3; ++k) { float t = (float)px[i][k] - c[j][k]; d += t * t * w[k]; } if (d < bd) bd = d, best = j; } e += bd; bits |= (u32)best << 2 * i; } return e; }
// Dark blocks: five bits of red and blue beside six of green turn a dark grey into purple and green spots once strong light falls on it. So the ends are looked for with what is off in hue counting for more.
static float fitHue(const u8 px[16][4], unsigned a, unsigned b, u32 &bits) { u8 q[8] = { (u8)a, (u8)(a >> 8), (u8)b, (u8)(b >> 8) }, c[4][4]; colors(q, c, false); float e = 0; bits = 0; for (int i = 0; i < 16; ++i) { float bd = 1e30f; int best = 0; for (int j = 0; j < 4; ++j) { const float r = (float)px[i][0] - c[j][0], g = (float)px[i][1] - c[j][1], u = (float)px[i][2] - c[j][2], d = 0.8f * r * r + 1.5f * g * g + 0.7f * u * u + 4 * (r - g) * (r - g) + 3 * (u - g) * (u - g); if (d < bd) bd = d, best = j; } e += bd; bits |= (u32)best << 2 * i; } return e; }
static void darkEnds(const u8 px[16][4], unsigned &ba, unsigned &bb, u32 &bits)
{
    float best = fitHue(px, ba, bb, bits); auto take = [&](unsigned a, unsigned b) { if (a < b) std::swap(a, b); if (a == b) return false; u32 q; const float e = fitHue(px, a, b, q); if (e < best) { best = e; ba = a; bb = b; bits = q; return true; } return false; };
    int lo = 255, hi = 0; for (int i = 0; i < 16; ++i) lo = std::min<int>(lo, px[i][1]), hi = std::max<int>(hi, px[i][1]); for (int i = lo / 8; i <= hi / 8 + 1; ++i) for (int j = lo / 8; j < i; ++j) take(i << 11 | i << 6 | i, j << 11 | j << 6 | j); // greys to begin with
    for (int n = 0; n < 24; ++n) { bool any = false; const unsigned a = ba, b = bb; for (int k = 0; k < 6 && !any; ++k) for (int s = -1; s < 2; s += 2) { const int sh[3] = { 11, 5, 0 }, m[3] = { 31, 63, 31 }; unsigned x[2] = { a, b }; unsigned &y = x[k / 3]; const int v = (int)(y >> sh[k % 3] & m[k % 3]) + s; if (v < 0 || v > m[k % 3]) continue; y = (y & ~(m[k % 3] << sh[k % 3])) | v << sh[k % 3]; if (take(x[0], x[1])) { any = true; break; } } if (!any) break; }
}
static void block1(const u8 px[16][4], u8 *out) {
    static const float W[3] = { 0.8f, 1.5f, 0.7f }; float m[3] = {}, c[6] = {}, d[3] = { 1, 1, 1 }; for (int i = 0; i < 16; ++i) for (int k = 0; k < 3; ++k) m[k] += px[i][k] / 16.0f;
    for (int i = 0; i < 16; ++i) { float r = px[i][0] - m[0], g = px[i][1] - m[1], b = px[i][2] - m[2]; c[0] += r * r; c[1] += r * g; c[2] += r * b; c[3] += g * g; c[4] += g * b; c[5] += b * b; }
    for (int n = 0; n < 8; ++n) { float e[3] = { c[0] * d[0] + c[1] * d[1] + c[2] * d[2], c[1] * d[0] + c[3] * d[1] + c[4] * d[2], c[2] * d[0] + c[4] * d[1] + c[5] * d[2] }, l = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); if (l < 1e-3f) break; for (int k = 0; k < 3; ++k) d[k] = e[k] / l; }
    float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); for (int k = 0; k < 3; ++k) d[k] /= dl; float lo = 1e9f, hi = -1e9f; for (int i = 0; i < 16; ++i) { float t = 0; for (int k = 0; k < 3; ++k) t += (px[i][k] - m[k]) * d[k]; lo = std::min(lo, t); hi = std::max(hi, t); }
    float best = 1e30f; unsigned ba = 0, bb = 0; u32 bits = 0;
    for (int tr = 0; tr < 2; ++tr) { float in = tr ? (hi - lo) / 24 : 0, A[3], B[3]; for (int k = 0; k < 3; ++k) A[k] = m[k] + d[k] * (hi - in), B[k] = m[k] + d[k] * (lo + in);
        for (int it = 0; it < 3; ++it) { unsigned a = to565(A), b = to565(B); if (a < b) std::swap(a, b); u32 q; float e = fit(px, a, b, q, W); if (e < best) best = e, ba = a, bb = b, bits = q; if (a == b) break;
            static const float wa[4] = { 1, 0, 2 / 3.0f, 1 / 3.0f }; float aa = 0, ab = 0, b2 = 0, ax[3] = {}, bx[3] = {}; for (int i = 0; i < 16; ++i) { float w = wa[q >> 2 * i & 3], v = 1 - w; aa += w * w; ab += w * v; b2 += v * v; for (int k = 0; k < 3; ++k) ax[k] += w * px[i][k], bx[k] += v * px[i][k]; } float det = aa * b2 - ab * ab; if (fabsf(det) < 1e-4f) break; for (int k = 0; k < 3; ++k) { A[k] = (ax[k] * b2 - bx[k] * ab) / det; B[k] = (bx[k] * aa - ax[k] * ab) / det; } } }
    int top = 0; for (int i = 0; i < 16; ++i) for (int k = 0; k < 3; ++k) top = std::max<int>(top, px[i][k]); if (top < 72 && top > 0 && !getenv("OLDDARK")) { if (ba == bb) { if (ba < 0xFFFF) ++ba; else --bb; } darkEnds(px, ba, bb, bits); }
    if (ba == bb) bits = 0; out[0] = ba; out[1] = ba >> 8; out[2] = bb; out[3] = bb >> 8; memcpy(out + 4, &bits, 4);
}
static void block4(const u8 px[16][4], int ch, u8 *out) { int lo = 255, hi = 0; for (int i = 0; i < 16; ++i) lo = std::min<int>(lo, px[i][ch]), hi = std::max<int>(hi, px[i][ch]); out[0] = hi; out[1] = lo; u64 b = 0; for (int i = 0; i < 16; ++i) { int s = hi > lo ? ((hi - px[i][ch]) * 7 + (hi - lo) / 2) / (hi - lo) : 0; b |= (u64)(s == 0 ? 0 : s == 7 ? 1 : s + 1) << 3 * i; } for (int i = 0; i < 6; ++i) out[2 + i] = b >> 8 * i; }
static unsigned order(unsigned x, unsigned y, unsigned w, unsigned h) { unsigned o = 0, s = 0; while ((2u << s) <= (w < h ? w : h)) ++s; for (unsigned b = 0; b < s; ++b) o |= (y >> b & 1) << 2 * b | (x >> b & 1) << (2 * b + 1); return o | ((w > h ? x : y) >> s) << 2 * s; } // the chip's: y lowest, over the shorter side (proven by the Reflex port on a real Vita)
enum { T_UBC1, T_UBC3, T_565, T_UBC4, T_8888 };
static void encode(Pix &p, int fmt, std::vector<u8> &out) { // one level
    size_t at = out.size(); if (fmt == T_565 || fmt == T_8888) { int b = fmt == T_565 ? 2 : 4; out.resize(at + p.w * p.h * b); for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) { u8 *s = p.at(x, y), *d = &out[at + order(x, y, p.w, p.h) * b]; if (b == 4) memcpy(d, s, 4); else { u16 v = s[0] >> 3 << 11 | s[1] >> 2 << 5 | s[2] >> 3; memcpy(d, &v, 2); } } return; }
    int bw = p.w / 4, bh = p.h / 4, bs = fmt == T_UBC3 ? 16 : 8; out.resize(at + bw * bh * bs); for (int y = 0; y < bh; ++y) for (int x = 0; x < bw; ++x) { u8 q[16][4]; for (int j = 0; j < 4; ++j) memcpy(q[j * 4], p.at(x * 4, y * 4 + j), 16); u8 *d = &out[at + order(x, y, bw, bh) * bs]; if (fmt == T_UBC4) block4(q, 0, d); else { if (fmt == T_UBC3) block4(q, 3, d), d += 8; block1(q, d); } }
}
template <class F> static void parallel(int n, F f) { std::atomic<int> i(0); std::vector<std::thread> t; int c = std::max(1u, std::thread::hardware_concurrency() * 3 / 4); for (int k = 0; k < c; ++k) t.emplace_back([&] { for (int j; (j = i++) < n;) f(j); }); for (auto &x : t) x.join(); }
