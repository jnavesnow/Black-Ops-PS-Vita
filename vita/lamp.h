// The PC's primary lights and how far they reach, for the baker (walls, placed models) and the Vita (what moves).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#pragma pack(push, 1)
struct CL { uint8_t type, shadow, exponent; char priority; int16_t cull; uint8_t pad[2]; float color[3], dir[3], org[3], radius, cosOuter, cosInner, cosExp, rot, trans, mip, diffuse[4], spec[4], att[4], fall[4], angle[4], aAbB[4], c0[4], c1[4], c2[4]; };
#pragma pack(pop)
struct V3 { float x, y, z; V3 operator+(V3 b) const { return { x + b.x, y + b.y, z + b.z }; } V3 operator-(V3 b) const { return { x - b.x, y - b.y, z - b.z }; } V3 operator*(float s) const { return { x * s, y * s, z * s }; } }; static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; } static V3 cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; } static V3 norm(V3 a) { float l = sqrtf(dot(a, a)); return l > 0 ? a * (1 / l) : a; }
static V3 v3(const float *p) { return { p[0], p[1], p[2] }; } static float sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; } static float smooth(float s) { return s * s * (3 - 2 * s); }
// How much of light l comes in at p (the colour, the angle to the surface and the shadow are the caller's): the maths of the PC's lit shaders (lmap, techniques 13 and 15; r_draw_shadowablelight.cpp).
static float reach(const CL &l, V3 p, V3 &to) {
    if (l.type == 1) { to = norm(v3(l.dir)); return 1; } V3 d = v3(l.org) - p; float len = sqrtf(dot(d, d)); to = len > 0 ? d * (1 / len) : V3{ 0, 0, 1 };
    float sA = l.fall[0] == l.fall[2] ? 1 : 1 / (l.fall[2] - l.fall[0]), sB = l.fall[0] == l.fall[2] ? -l.fall[0] : -l.fall[0] * sA, eA = l.fall[3] == l.fall[1] ? -1 : 1 / (l.fall[3] - l.fall[1]), eB = l.fall[3] == l.fall[1] ? l.fall[1] : -l.fall[1] * eA; float a0 = l.att[0] + 0.000015287891f;
    if (l.type == 3) { float s = smooth(sat(len * sA + sB)), e = smooth(sat(len * eA + eB)); return fmaxf(0.0f, s * e * (a0 + l.att[1] * len + l.att[2] * len * len)); }
    if (l.type != 2) return 0;
    V3 f = norm(v3(l.dir) * -1), up; { float ax = fabsf(f.x), ay = fabsf(f.y), az = fabsf(f.z); V3 e = ax <= ay && ax <= az ? V3{ 1, 0, 0 } : ay <= az ? V3{ 0, 1, 0 } : V3{ 0, 0, 1 }; up = norm(e - f * dot(e, f)); } V3 right = norm(cross(up, f)); float c = cosf(l.angle[2]), s = sinf(l.angle[2]); V3 r2 = right * c + up * s, u2 = up * c - right * s;
    V3 q = p - v3(l.org); float vz = dot(q, f); if (vz <= 0) return 0; float co = l.cosOuter / sqrtf(1 - l.cosOuter * l.cosOuter), n = fmaxf(0.001f, l.fall[0]), fr = l.fall[1], Q = fr / (fr - n), x = fabsf(dot(q, r2) * co / vz), y = fabsf(dot(q, u2) * co / vz), D = vz * Q - Q * n;
    float bx = 1 / (l.aAbB[0] - l.aAbB[1]), by = 1 / (l.aAbB[2] - l.aAbB[3]); float rs = smooth(sat(D * sA + sB)), re = smooth(sat(D * eA + eB)), ry = smooth(sat(y * by - l.aAbB[3] * by)), rx = smooth(sat(x * bx - l.aAbB[1] * bx)), cone;
    if (l.angle[3] == 0) cone = rx * ry; else { float k = 2 / l.angle[3]; float o = powf(powf(x * l.aAbB[2], k) + powf(y * l.aAbB[0], k), -1 / k), i = powf(powf(x * l.aAbB[3], k) + powf(y * l.aAbB[1], k), -1 / k); (void)i; float A = l.aAbB[0] * l.aAbB[2], B = l.aAbB[1] * l.aAbB[3]; float den = i * B - o * A; cone = smooth(sat(den == 0 ? 1 : (i * B - 1) / den)); }
    return fmaxf(0.0f, cone * rs * re * (a0 + l.att[1] * D + l.att[2] * D * D));
}
