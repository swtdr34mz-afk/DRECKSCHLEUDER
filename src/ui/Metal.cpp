/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SCHALL&RAUM; DRECKSCHLEUDER) */
/* The metal parts traced as solids in light (from HEXENKESSEL 0.1.1's toggles): the toggle switches, and the patch
 * jacks as on the classic's patchbay - the polished hex nut, the sleeve's rim standing out of it, the dark throat with
 * the contact's bar across it. Each made once and kept. */
#include "Metal.h"
#include <cmath>
#include <map>
#include <thread>
#include <vector>
#include "../SwtdPicture.h"

namespace sr_metal
{
namespace
{
struct V3 { float x, y, z; };
inline V3 norm3(V3 v)
{
    float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 0.0f ? V3{v.x / l, v.y / l, v.z / l} : V3{0, 0, 1};
}
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
inline float smooth(float a, float b, float x)
{
    float t = clamp01((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
const V3 LAMP = norm3({0.55f, -0.6f, 0.75f});         /* the lamp, upper right (as the powder coat sees it) */
inline void put(juce::Image::BitmapData &bd, int x, int y, float r, float g, float b, float a)
{
    bd.setPixelColour(x, y, juce::Colour::fromFloatRGBA(clamp01(r), clamp01(g), clamp01(b), clamp01(a)));
}
} // namespace

namespace
{
struct TgScene {
    V3 a, b;          /* the lever's base and tip */
    float nutRot = 0.0f;
    V3 panel{0.45f, 0.33f, 0.06f};
};
inline V3 v3(float x, float y, float z) { return {x, y, z}; }
inline V3 sub3(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 add3(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 mul3(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float len3(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float len2(float x, float y) { return std::sqrt(x * x + y * y); }
/* a hexagon (2D, apothem r) */
inline float sdHex(float px, float py, float r)
{
    const float kx = -0.866025404f, ky = 0.5f, kz = 0.577350269f;
    px = std::fabs(px), py = std::fabs(py);
    float d = 2.0f * std::min(kx * px + ky * py, 0.0f);
    px -= d * kx, py -= d * ky;
    px -= juce::jlimit(-kz * r, kz * r, px);
    py -= r;
    return len2(px, py) * (py > 0.0f ? 1.0f : -1.0f);
}
/* a cone with rounded ends between a (radius r1) and b (radius r2) */
inline float sdRoundCone(V3 p, V3 a, V3 b, float r1, float r2)
{
    V3 ba = sub3(b, a);
    float l2 = dot3(ba, ba), rr = r1 - r2, a2 = l2 - rr * rr, il2 = 1.0f / l2;
    V3 pa = sub3(p, a);
    float y = dot3(pa, ba), z = y - l2;
    V3 xv = sub3(mul3(pa, l2), mul3(ba, y));
    float x2 = dot3(xv, xv), y2 = y * y * l2, z2 = z * z * l2;
    float k = (rr > 0 ? 1.0f : -1.0f) * rr * rr * x2;
    if ((z > 0 ? 1.0f : -1.0f) * a2 * z2 > k)
        return std::sqrt(x2 + z2) * il2 - r2;
    if ((y > 0 ? 1.0f : -1.0f) * a2 * y2 < k)
        return std::sqrt(x2 + y2) * il2 - r1;
    return (std::sqrt(x2 * a2 * il2) + y * rr) * il2 - r1;
}
/* an upright cylinder from z0 to z1, its edges rounded by e */
inline float sdCyl(V3 p, float r, float z0, float z1, float e)
{
    float dx = len2(p.x, p.y) - (r - e), dz = std::fabs(p.z - (z0 + z1) * 0.5f) - ((z1 - z0) * 0.5f - e);
    return std::min(std::max(dx, dz), 0.0f) + len2(std::max(dx, 0.0f), std::max(dz, 0.0f)) - e;
}
constexpr float NUT_Z0 = 0.5f, NUT_Z1 = 3.1f, BUSH_Z1 = 6.0f;
/* the scene: its distance, and which part (1 washer, 2 nut, 3 bushing, 4 lever) */
inline float tgMap(const TgScene &s, V3 p, int &id)
{
    float best = 1e9f;
    /* the washer */
    float dw = sdCyl(p, 7.7f, 0.0f, NUT_Z0, 0.15f);
    if (dw < best)
        best = dw, id = 1;
    /* the nut: a hexagon, its top corners turned off round */
    float cr = std::cos(s.nutRot), sr = std::sin(s.nutRot);
    float hx = p.x * cr - p.y * sr, hy = p.x * sr + p.y * cr;
    float dh = sdHex(hx, hy, 6.4f);
    float dz = std::fabs(p.z - (NUT_Z0 + NUT_Z1) * 0.5f) - (NUT_Z1 - NUT_Z0) * 0.5f;
    float dn = std::max(dh, dz);
    float turned = len2(p.x, p.y) + (p.z - NUT_Z1 + 0.6f) * 1.1f - 7.35f;     /* (the chamfer: a cone, the corners only) */
    dn = std::max(dn, turned);
    if (dn < best)
        best = dn, id = 2;
    /* the bushing: threads round it, a turned rim on top */
    if (p.z > NUT_Z1 - 0.5f) {
        float thread = 0.22f * std::fabs(std::sin((p.z + std::atan2(p.y, p.x) * 0.09f) * 9.0f));
        float db = sdCyl(p, 4.3f - thread, NUT_Z1 - 0.5f, BUSH_Z1, 0.35f);
        if (db < best)
            best = db, id = 3;
    }
    /* the lever: a collar in the bushing, then the bat - thin at its foot, full at its rounded head */
    float dl = std::min(sdRoundCone(p, s.a, add3(s.a, mul3(sub3(s.b, s.a), 0.10f)), 2.35f, 2.2f),
                        sdRoundCone(p, add3(s.a, mul3(sub3(s.b, s.a), 0.08f)), s.b, 1.25f, 1.95f));
    if (dl < best)
        best = dl, id = 4;
    return best;
}
inline float tgDist(const TgScene &s, V3 p)
{
    int id;
    return tgMap(s, p, id);
}
inline V3 tgNormal(const TgScene &s, V3 p)
{
    const float e = 0.02f;
    return norm3({tgDist(s, add3(p, v3(e, 0, 0))) - tgDist(s, sub3(p, v3(e, 0, 0))),
                  tgDist(s, add3(p, v3(0, e, 0))) - tgDist(s, sub3(p, v3(0, e, 0))),
                  tgDist(s, add3(p, v3(0, 0, e))) - tgDist(s, sub3(p, v3(0, 0, e)))});
}
/* a soft shadow towards a light */
inline float tgShadow(const TgScene &s, V3 p, V3 l)
{
    float res = 1.0f, t = 0.05f;
    for (int i = 0; i < 40 && t < 30.0f; ++i) {
        float h = tgDist(s, add3(p, mul3(l, t)));
        res = std::min(res, 7.0f * h / t);
        if (res < 0.01f)
            return 0.0f;
        t += juce::jlimit(0.08f, 1.2f, h);
    }
    return clamp01(res);
}
/* the room the chrome reflects: the key light's soft box upper left, the lamp upper right, a window strip, the
 * ceiling's dim grey; below the horizon the panel's colour */
inline V3 tgEnv(const TgScene &s, V3 r)
{
    /* the room, as chrome shows it: mostly dark, with bright things in it. Below the horizon the panel (its colour,
     * darkened in the metal); round the horizon the walls - dark, with a big window upper left and a smaller one to
     * the right; above, a large soft box over the desk and the lamp. Hard, bright edges against the dark: chrome. */
    float az = std::atan2(r.y, r.x);
    auto win = [&](float centre, float width, float zlo, float zhi) {
        float d = std::fabs(std::remainder(az - centre, 6.2831853f));
        return smooth(width, width * 0.8f, d) * smooth(zlo - 0.05f, zlo + 0.02f, r.z) * (1.0f - smooth(zhi - 0.02f, zhi + 0.05f, r.z));
    };
    if (r.z < 0.0f) {
        /* the panel in the metal: dark close by (the switch's own shadow, the grime round it), lighter and more its
         * colour further off, towards the horizon */
        float far = smooth(-0.9f, -0.05f, r.z);
        V3 pc = add3(mul3(s.panel, 0.12f + 0.45f * far), v3(0.05f + 0.1f * far, 0.05f + 0.1f * far, 0.055f + 0.1f * far));
        float edge = 0.6f * std::exp(-std::fabs(r.z) * 12.0f) * (0.5f + win(-2.25f, 0.9f, -1.0f, 1.0f));
        return add3(pc, v3(edge, edge * 0.97f, edge * 0.9f));
    }
    float v = 0.30f + 0.12f * clamp01(-std::cos(az + 0.8f)) - 0.12f * r.z;   /* (a lit room: grey walls, lighter towards the key light) */
    v += 1.7f * win(-2.25f, 0.55f, 0.02f, 0.55f);                          /* the big window, upper left */
    v += 0.9f * win(-0.55f, 0.22f, 0.05f, 0.35f);                          /* a small one, upper right */
    v += 0.35f * win(1.6f, 0.9f, 0.0f, 0.18f);                             /* a pale wall behind you */
    float box = smooth(0.80f, 0.90f, dot3(r, norm3({-0.25f, -0.3f, 1.0f})));
    v += 1.5f * box;                                                       /* the soft box over the desk */
    v += 3.0f * smooth(0.975f, 0.992f, dot3(r, LAMP));                     /* the lamp */
    return {v * 1.0f, v * 0.99f, v * 1.02f};
}
} // namespace

static juce::Image traceToggle(float sc, int position, int positions, int variant, juce::Colour panelUnder)
{
    const float WU = 40.0f, HU = 54.0f;                  /* the picture, in units; the switch at its centre */
    const int SW = juce::jmax(4, (int)std::ceil(WU * sc)), SH = juce::jmax(4, (int)std::ceil(HU * sc));
    juce::Image img = swtd::picture(juce::Image::ARGB, SW, SH, true);
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    TgScene s;
    s.nutRot = 0.13f + 0.37f * (float)variant;
    s.panel = {panelUnder.getFloatRed(), panelUnder.getFloatGreen(), panelUnder.getFloatBlue()};
    /* the lever: up (-y on the panel), down, or (three positions) straight */
    float lean = positions == 3 ? (position == 0 ? -1.0f : (position == 1 ? 0.0f : 1.0f)) : (position == 0 ? -1.0f : 1.0f);
    const float th = 0.42f * lean + 0.015f * (float)(variant - 1), len = 15.5f;
    s.a = v3(0.0f, 0.0f, 5.2f);
    s.b = add3(s.a, v3(0.012f * (float)(variant - 1) * len, std::sin(th) * len, std::cos(th) * len));
    /* the view: from above, a little from the front (a point at height h shows h * 0.5 further up) */
    const V3 rd = norm3({0.0f, -0.5f, -1.0f});
    const float ZT = 24.0f;
    const V3 Ldir = norm3({-0.4f, -0.5f, 1.25f});      /* (the shadows: from the key light, its broad box higher up) */
    for (int y = 0; y < SH; ++y)
        for (int x = 0; x < SW; ++x) {
            float accR = 0, accG = 0, accB = 0, cov = 0, shA = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx) {
                    float px = ((float)x + 0.25f + 0.5f * (float)sx) / sc - WU * 0.5f;
                    float py = ((float)y + 0.25f + 0.5f * (float)sy) / sc - HU * 0.5f + 5.0f;
                    /* the ray: through the panel point (px, py) at z = 0, from above it along rd */
                    V3 ro = v3(px, py + rd.y / rd.z * ZT, ZT);
                    float t = 0.0f;
                    int id = 0;
                    bool hit = false;
                    /* (quickly past what is far from the switch) */
                    if (len2(px, py) > 26.0f) {
                        continue;
                    }
                    for (int i = 0; i < 90; ++i) {
                        V3 p = add3(ro, mul3(rd, t));
                        if (p.z < -0.01f)
                            break;
                        float d = tgMap(s, p, id);
                        if (d < 0.004f) {
                            hit = true;
                            break;
                        }
                        t += d * 0.9f;
                        if (t > 60.0f)
                            break;
                    }
                    if (!hit) {
                        /* the panel: the switch's shadow on it, soft, darker close to the washer */
                        V3 pp = v3(px, py, 0.0f);
                        float sh = 1.0f - tgShadow(s, add3(pp, v3(0, 0, 0.02f)), Ldir);
                        float ao = std::exp(-std::max(0.0f, len2(px, py) - 7.7f) * 1.1f) * 0.25f;
                        shA += clamp01(sh * 0.55f + ao);
                        continue;
                    }
                    V3 p = add3(ro, mul3(rd, t));
                    V3 n = tgNormal(s, p);
                    V3 v = mul3(rd, -1.0f);
                    V3 r = sub3(rd, mul3(n, 2.0f * dot3(rd, n)));
                    float cosv = clamp01(dot3(n, v));
                    /* the materials: polished chrome (lever), bright nickel (nut), satin (bushing, washer) */
                    float rough = id == 4 ? 0.04f : (id == 2 ? 0.18f : (id == 3 ? 0.35f : 0.5f));
                    V3 base = id == 4 ? v3(0.92f, 0.91f, 0.90f) : (id == 2 ? v3(0.86f, 0.85f, 0.83f) : v3(0.78f, 0.77f, 0.75f));
                    /* (the lever, round and polished, catches the room all round it: what would mirror the panel
                     * right below it mirrors the walls and windows instead - as a chrome bat always looks lit) */
                    V3 rl = r;
                    if (id == 4 && rl.z < 0.0f)
                        rl = norm3({rl.x, rl.y, -rl.z * 0.3f});
                    V3 env = tgEnv(s, rl);
                    /* (rougher metal: the room blurred - a few reflections around the mirror direction) */
                    if (rough > 0.1f) {
                        V3 e2 = tgEnv(s, norm3(add3(rl, v3(rough, 0, 0)))), e3 = tgEnv(s, norm3(add3(rl, v3(-rough, 0, 0)))),
                           e4 = tgEnv(s, norm3(add3(rl, v3(0, rough, 0)))), e5 = tgEnv(s, norm3(add3(rl, v3(0, -rough, rough))));
                        env = mul3(add3(add3(env, e2), add3(add3(e3, e4), e5)), 0.2f);
                    }
                    float fres = 0.6f + 0.4f * std::pow(1.0f - cosv, 5.0f);
                    float shadow = 0.35f + 0.65f * tgShadow(s, add3(p, mul3(n, 0.05f)), Ldir);
                    float diff = clamp01(dot3(n, Ldir)) * shadow;
                    /* occlusion: deep in the nut's corners, in the threads, at the lever's foot */
                    float occ = clamp01(tgDist(s, add3(p, mul3(n, 0.6f))) / 0.6f);
                    occ = 0.45f + 0.55f * occ;
                    /* the threads' grime, the nut's wear; turning marks on the flat faces (fine rings) */
                    float grime = id == 3 ? 0.25f * (1.0f - occ) : 0.0f;
                    if ((id == 1 || id == 2) && n.z > 0.9f) {
                        float rr2 = len2(p.x, p.y);
                        float rings = 0.5f + 0.5f * std::sin(rr2 * 26.0f + 3.0f * std::sin(rr2 * 2.3f + (float)variant));
                        env = mul3(env, 0.82f + 0.3f * rings);
                    }
                    V3 c = v3(base.x * (env.x * fres * (0.75f + 0.25f * shadow) + 0.12f * diff),
                              base.y * (env.y * fres * (0.75f + 0.25f * shadow) + 0.12f * diff),
                              base.z * (env.z * fres * (0.75f + 0.25f * shadow) + 0.12f * diff));
                    c = mul3(c, occ * (1.0f - grime));
                    /* tone: soft roll-off of the hottest highlights (the metal never clips flat white) */
                    auto tone = [](float u) { return u / (1.0f + 0.35f * u); };
                    accR += tone(c.x) * 1.18f;
                    accG += tone(c.y) * 1.18f;
                    accB += tone(c.z) * 1.18f;
                    cov += 1.0f;
                }
            float covA = cov / 4.0f, sa = shA / 4.0f;
            if (cov > 0.0f) {
                float a = covA + sa * (1.0f - covA), k = a > 0.0f ? covA / a : 0.0f;
                put(bd, x, y, accR / cov * k, accG / cov * k, accB / cov * k, a);
            } else if (sa > 0.003f)
                put(bd, x, y, 0.06f, 0.045f, 0.02f, sa);
        }
    return img;
}


/* ===================================================================================== the jacks === */
/* A patch jack as on the classic's patchbay: a polished hex nut (its corners turned off), the sleeve's rim standing a
 * little out of it, and inside the dark throat the contact's bar across. Traced like the toggles; the throat gets
 * darker the deeper the ray goes. */
namespace
{
struct JkScene {
    float nutRot = 0.0f, A = 10.2f;
    float barY = 0.7f, barTilt = 0.0f;
    V3 panel{0.3f, 0.3f, 0.32f};
    TgScene env;                          /* (its room: the toggles' studio, with this panel's colour) */
};
constexpr float JK_NUT_Z1 = 2.9f, JK_RIM_Z1 = 3.6f, JK_HOLE = 5.3f, JK_SLEEVE = 6.7f, JK_FLOOR = -8.0f;
inline float jkMap(const JkScene &s, V3 p, int &id)
{
    float best = 1e9f;
    float rxy = len2(p.x, p.y);
    /* the nut, its hole */
    float cr = std::cos(s.nutRot), sr = std::sin(s.nutRot);
    float hx = p.x * cr - p.y * sr, hy = p.x * sr + p.y * cr;
    float dh = sdHex(hx, hy, s.A) - 0.35f;
    float dz = std::fabs(p.z - JK_NUT_Z1 * 0.5f) - JK_NUT_Z1 * 0.5f;
    float dn = std::max(dh, dz);
    dn = std::max(dn, rxy + (p.z - JK_NUT_Z1 + 0.8f) * 1.0f - s.A * 1.13f);
    dn = std::max(dn, -(rxy - JK_SLEEVE));
    if (dn < best) best = dn, id = 2;
    /* the sleeve: a tube, its rim rounded, out of the nut a little */
    float ds = std::max(sdCyl(p, JK_SLEEVE, JK_FLOOR, JK_RIM_Z1, 0.45f), -(rxy - JK_HOLE));
    if (ds < best) best = ds, id = 3;
    /* the contact's bar across the throat, a hair tilted */
    V3 q = v3(p.x, p.y - s.barY - p.x * s.barTilt, p.z + 1.3f);
    float bx = std::fabs(q.x) - 5.2f, by = std::fabs(q.y) - 0.6f, bz = std::fabs(q.z) - 0.45f;
    float db = std::min(std::max(bx, std::max(by, bz)), 0.0f) + len3(v3(std::max(bx, 0.0f), std::max(by, 0.0f), std::max(bz, 0.0f))) - 0.12f;
    if (db < best) best = db, id = 5;
    /* the throat's floor */
    float df = p.z - JK_FLOOR;
    if (df < best) best = df, id = 6;
    return best;
}
inline float jkDist(const JkScene &s, V3 p) { int id; return jkMap(s, p, id); }
inline V3 jkNormal(const JkScene &s, V3 p)
{
    const float e = 0.02f;
    return norm3({jkDist(s, add3(p, v3(e, 0, 0))) - jkDist(s, sub3(p, v3(e, 0, 0))),
                  jkDist(s, add3(p, v3(0, e, 0))) - jkDist(s, sub3(p, v3(0, e, 0))),
                  jkDist(s, add3(p, v3(0, 0, e))) - jkDist(s, sub3(p, v3(0, 0, e)))});
}
inline float jkShadow(const JkScene &s, V3 p, V3 l)
{
    float res = 1.0f, t = 0.05f;
    for (int i = 0; i < 40 && t < 30.0f; ++i) {
        float h = jkDist(s, add3(p, mul3(l, t)));
        res = std::min(res, 7.0f * h / t);
        if (res < 0.01f) return 0.0f;
        t += juce::jlimit(0.08f, 1.2f, h);
    }
    return clamp01(res);
}
} // namespace

static juce::Image traceJack(float sc, int variant, juce::Colour panelUnder)
{
    const float WU = 32.0f, HU = 32.0f;
    const int SW = juce::jmax(4, (int)std::ceil(WU * sc)), SH = juce::jmax(4, (int)std::ceil(HU * sc));
    juce::Image img = swtd::picture(juce::Image::ARGB, SW, SH, true);
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    JkScene s;
    s.nutRot = 0.21f + 0.29f * (float)(variant % 5);
    s.barTilt = 0.03f * (float)((variant % 3) - 1);
    s.barY = 0.5f + 0.15f * (float)(variant % 2);
    s.panel = {panelUnder.getFloatRed(), panelUnder.getFloatGreen(), panelUnder.getFloatBlue()};
    s.env.panel = s.panel;
    const V3 rd = norm3({0.0f, -0.35f, -1.0f});
    const float ZT = 24.0f;
    const V3 Ldir = norm3({-0.4f, -0.5f, 1.25f});
    for (int y = 0; y < SH; ++y)
        for (int x = 0; x < SW; ++x) {
            float accR = 0, accG = 0, accB = 0, cov = 0, shA = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx) {
                    float px = ((float)x + 0.25f + 0.5f * (float)sx) / sc - WU * 0.5f;
                    float py = ((float)y + 0.25f + 0.5f * (float)sy) / sc - HU * 0.5f + 1.0f;
                    if (len2(px, py) > 15.5f) continue;
                    V3 ro = v3(px, py + rd.y / rd.z * ZT, ZT);
                    float t = 0.0f;
                    int id = 0;
                    bool hit = false;
                    for (int i = 0; i < 120; ++i) {
                        V3 p = add3(ro, mul3(rd, t));
                        if (p.z < -0.01f && len2(p.x, p.y) > JK_HOLE + 0.3f) break;     /* (the panel) */
                        float d = jkMap(s, p, id);
                        if (d < 0.004f) { hit = true; break; }
                        t += d * 0.85f;
                        if (t > 70.0f) break;
                    }
                    if (!hit) {
                        V3 pp = add3(ro, mul3(rd, (ZT - 0.0f) / -rd.z));
                        float sh = 1.0f - jkShadow(s, v3(pp.x, pp.y, 0.02f), Ldir);
                        float ao = std::exp(-std::max(0.0f, len2(px, py) - s.A * 1.1f) * 1.0f) * 0.3f;
                        shA += clamp01(sh * 0.5f + ao);
                        continue;
                    }
                    V3 p = add3(ro, mul3(rd, t));
                    V3 n = jkNormal(s, p);
                    V3 r = sub3(rd, mul3(n, 2.0f * dot3(rd, n)));
                    float cosv = clamp01(dot3(n, mul3(rd, -1.0f)));
                    /* the materials: polished nickel nut, bright sleeve rim, the bar's dull nickel, the black floor */
                    float rough = id == 2 ? 0.16f : (id == 3 ? 0.08f : 0.4f);
                    V3 base = id == 2 ? v3(0.9f, 0.89f, 0.86f) : (id == 3 ? v3(0.95f, 0.94f, 0.91f) : (id == 5 ? v3(0.85f, 0.83f, 0.78f) : v3(0.05f, 0.05f, 0.05f)));
                    V3 env = tgEnv(s.env, r);
                    if (rough > 0.1f) {
                        V3 e2 = tgEnv(s.env, norm3(add3(r, v3(rough, 0, 0)))), e3 = tgEnv(s.env, norm3(add3(r, v3(-rough, 0, 0)))),
                           e4 = tgEnv(s.env, norm3(add3(r, v3(0, rough, 0)))), e5 = tgEnv(s.env, norm3(add3(r, v3(0, -rough, rough))));
                        env = mul3(add3(add3(env, e2), add3(add3(e3, e4), e5)), 0.2f);
                    }
                    float fres = 0.6f + 0.4f * std::pow(1.0f - cosv, 5.0f);
                    if (id == 2 && n.z < 0.95f) fres *= 0.55f + 0.8f * clamp01(dot3(n, LAMP) + 0.2f);   /* (the facets: each its own light) */
                    float shadow = 0.35f + 0.65f * jkShadow(s, add3(p, mul3(n, 0.05f)), Ldir);
                    float diff = clamp01(dot3(n, Ldir)) * shadow;
                    float occ = 0.4f + 0.6f * clamp01(jkDist(s, add3(p, mul3(n, 0.6f))) / 0.6f);
                    /* the throat: the deeper, the darker (the light hardly gets down there) */
                    float depth = p.z < 0.0f ? std::exp(p.z * 0.28f) : 1.0f;
                    if (id == 5) depth = std::max(depth, 0.55f);
                    if ((id == 2) && n.z > 0.9f) {                 /* (turning marks on the nut's face) */
                        float rr2 = len2(p.x, p.y);
                        float rings = 0.5f + 0.5f * std::sin(rr2 * 24.0f + 3.0f * std::sin(rr2 * 2.1f + (float)variant));
                        env = mul3(env, 0.84f + 0.28f * rings);
                    }
                    float grime = id == 2 ? 0.18f * smooth(0.6f, 0.0f, std::fabs(len2(p.x, p.y) - JK_SLEEVE) ) * (1.0f - occ) : 0.0f;
                    V3 c = v3(base.x * (env.x * fres * (0.75f + 0.25f * shadow) + 0.12f * diff),
                              base.y * (env.y * fres * (0.75f + 0.25f * shadow) + 0.12f * diff),
                              base.z * (env.z * fres * (0.75f + 0.25f * shadow) + 0.12f * diff));
                    if (id == 6) c = v3(0.012f, 0.012f, 0.013f);
                    c = mul3(c, occ * depth * (1.0f - grime));
                    auto tone = [](float u) { return u / (1.0f + 0.35f * u); };
                    accR += tone(c.x) * 1.12f;
                    accG += tone(c.y) * 1.12f;
                    accB += tone(c.z) * 1.12f;
                    cov += 1.0f;
                }
            float covA = cov / 4.0f, sa = shA / 4.0f;
            if (cov > 0.0f) {
                float a = covA + sa * (1.0f - covA), k = a > 0.0f ? covA / a : 0.0f;
                put(bd, x, y, accR / cov * k, accG / cov * k, accB / cov * k, a);
            } else if (sa > 0.003f)
                put(bd, x, y, 0.02f, 0.02f, 0.025f, sa);
        }
    return img;
}


/* ================================================================== the pedal's footswitches and knobs === */
/* Traced like the toggles, from the same eye (above, a little from the front: a point h units high shows h/2
 * further up) in the same room. The footswitch: a nickel washer, the hex nut, the threaded bushing, the plunger's
 * rod and the cylinder cap with its rounded edge - its top dulled and scratched by shoes. The knob: machined
 * aluminium, black anodized - a skirt, a knurled side, a diamond-cut chamfer where the bare metal shines, a flat top
 * with its turning rings; worn: the anodizing scuffed off the knurl's ridges and scratched on the top. */
namespace
{
inline juce::uint32 hsh(int x, int y, juce::uint32 s)
{
    juce::uint32 h = (juce::uint32)x * 374761393u + (juce::uint32)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hfl(juce::uint32 h) { return (float)(h & 0xffffff) / 16777216.0f; }
inline float vnz(float x, float y, juce::uint32 s)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = hfl(hsh(xi, yi, s)), b = hfl(hsh(xi + 1, yi, s)), c = hfl(hsh(xi, yi + 1, s)), d = hfl(hsh(xi + 1, yi + 1, s));
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
/* scratches: thin straight lines at random, on a flat face (u, v in units); 0 .. 1 how deep at this point */
inline float scratchesAt(float u, float v, juce::uint32 seed, int n, float span)
{
    float s = 0.0f;
    for (int i = 0; i < n; i++) {
        juce::uint32 h = hsh(i, 7, seed);
        float cx = (hfl(h) - 0.5f) * span, cy = (hfl(h * 3u + 1u) - 0.5f) * span, a = hfl(h * 7u + 5u) * 3.14159f;
        float len = (0.2f + 0.8f * hfl(h * 11u + 3u)) * span * 0.6f, w = 0.12f + 0.25f * hfl(h * 13u + 9u);
        float dx = u - cx, dy = v - cy, ca = std::cos(a), sa = std::sin(a);
        float along = dx * ca + dy * sa, across = std::fabs(-dx * sa + dy * ca);
        if (std::fabs(along) > len * 0.5f) continue;
        float taper = 1.0f - std::fabs(along) / (len * 0.5f);
        s = std::max(s, (1.0f - smooth(0.0f, w, across)) * (0.3f + 0.7f * taper) * (0.4f + 0.6f * hfl(h * 17u)));
    }
    return s;
}
struct Mat { V3 base; float metal, rough, rings; bool lit = false; };   /* (lit: polished, catches the room all round - as a chrome bat looks lit) */

template <class MAP, class MAT>
juce::Image traceSolid(float sc, float x0, float y0, float WU, float HU, float zTop, V3 panelCol, MAP map, MAT mat)
{
    const int W = juce::jmax(4, (int)std::ceil(WU * sc)), H = juce::jmax(4, (int)std::ceil(HU * sc));
    juce::Image img = swtd::picture(juce::Image::ARGB, W, H, true);
    std::vector<juce::PixelARGB> px((size_t)W * (size_t)H);
    TgScene s;
    s.panel = panelCol;
    const V3 rd = norm3({0.0f, -0.5f, -1.0f}), Ldir = norm3({-0.4f, -0.5f, 1.25f});
    const float ZT = zTop + 4.0f;
    auto dist = [&](V3 p) { int id; return map(p, id); };
    auto normal = [&](V3 p) {
        const float e = 0.015f;
        return norm3({dist(add3(p, v3(e, 0, 0))) - dist(sub3(p, v3(e, 0, 0))), dist(add3(p, v3(0, e, 0))) - dist(sub3(p, v3(0, e, 0))),
                      dist(add3(p, v3(0, 0, e))) - dist(sub3(p, v3(0, 0, e)))});
    };
    auto softShadow = [&](V3 p, V3 l) {
        float res = 1.0f, t = 0.05f;
        for (int i = 0; i < 36 && t < 40.0f; ++i) {
            float h = dist(add3(p, mul3(l, t)));
            res = std::min(res, 6.0f * h / t);
            if (res < 0.01f) return 0.0f;
            t += juce::jlimit(0.1f, 1.6f, h);
        }
        return clamp01(res);
    };
    auto rows = [&](int ya, int yb) {
        for (int y = ya; y < yb; ++y)
            for (int x = 0; x < W; ++x) {
                float aR = 0, aG = 0, aB = 0, cov = 0, shA = 0;
                for (int sy = 0; sy < 2; ++sy)
                    for (int sx = 0; sx < 2; ++sx) {
                        float pxu = x0 + ((float)x + 0.25f + 0.5f * (float)sx) / sc, pyu = y0 + ((float)y + 0.25f + 0.5f * (float)sy) / sc;
                        V3 ro = v3(pxu, pyu + 0.5f * ZT, ZT);
                        float t = 0.0f;
                        int id = 0;
                        bool hit = false;
                        for (int i = 0; i < 140; ++i) {
                            V3 p = add3(ro, mul3(rd, t));
                            if (p.z < -0.01f) break;
                            float d = map(p, id);
                            if (d < 0.003f) { hit = true; break; }
                            t += d * 0.85f;
                        }
                        if (!hit) {
                            V3 pp = v3(pxu, pyu, 0.0f);
                            float sh = 1.0f - softShadow(add3(pp, v3(0, 0, 0.03f)), Ldir);
                            float ao = std::exp(-std::max(0.0f, dist(pp)) * 0.55f) * 0.35f;
                            shA += clamp01(sh * 0.62f + ao);
                            continue;
                        }
                        V3 p = add3(ro, mul3(rd, t));
                        V3 n = normal(p);
                        Mat m = mat(id, p, n);
                        V3 r = sub3(rd, mul3(n, 2.0f * dot3(rd, n)));
                        float cosv = clamp01(-dot3(n, rd));
                        if (m.lit && r.z < 0.2f) r = norm3({r.x, r.y, 0.2f + std::fabs(r.z) * 0.3f});
                        V3 env = tgEnv(s, r);
                        if (m.rough > 0.05f) {
                            float q = m.rough;
                            V3 e2 = tgEnv(s, norm3(add3(r, v3(q, 0, 0)))), e3 = tgEnv(s, norm3(add3(r, v3(-q, 0, 0)))),
                               e4 = tgEnv(s, norm3(add3(r, v3(0, q, 0)))), e5 = tgEnv(s, norm3(add3(r, v3(0, -q, q))));
                            env = mul3(add3(add3(env, e2), add3(add3(e3, e4), e5)), 0.2f);
                        }
                        if (m.rings > 0.0f) env = mul3(env, 1.0f - m.rings * 0.5f + m.rings * (0.5f + 0.5f * std::sin(len2(p.x, p.y) * 5.0f)));
                        float shadow = 0.35f + 0.65f * softShadow(add3(p, mul3(n, 0.06f)), Ldir);
                        float diff = clamp01(dot3(n, Ldir)) * shadow;
                        float occ = 0.45f + 0.55f * clamp01(dist(add3(p, mul3(n, 0.8f))) / 0.8f);
                        float fM = 0.62f + 0.38f * std::pow(1.0f - cosv, 5.0f), fD = 0.04f + 0.96f * std::pow(1.0f - cosv, 5.0f);
                        V3 c;
                        float kd = (1.0f - m.metal);
                        c.x = m.base.x * (m.metal * env.x * fM * (0.75f + 0.25f * shadow) + 0.10f * diff + kd * 0.75f * diff) + kd * fD * env.x * 0.5f;
                        c.y = m.base.y * (m.metal * env.y * fM * (0.75f + 0.25f * shadow) + 0.10f * diff + kd * 0.75f * diff) + kd * fD * env.y * 0.5f;
                        c.z = m.base.z * (m.metal * env.z * fM * (0.75f + 0.25f * shadow) + 0.10f * diff + kd * 0.75f * diff) + kd * fD * env.z * 0.5f;
                        c = mul3(c, occ);
                        auto tone = [](float u) { return u / (1.0f + 0.35f * u); };
                        aR += tone(c.x) * 1.18f; aG += tone(c.y) * 1.18f; aB += tone(c.z) * 1.18f;
                        cov += 1.0f;
                    }
                float covA = cov / 4.0f, sa = shA / 4.0f, a = covA + sa * (1.0f - covA), k = a > 0.0f && cov > 0.0f ? covA / a / cov : 0.0f;
                auto c8 = [](float v) { return (juce::uint8)juce::jlimit(0, 255, (int)std::lround(v * 255.0f)); };
                float r = cov > 0 ? aR * k : 0.0f, g = cov > 0 ? aG * k : 0.0f, b = cov > 0 ? aB * k : 0.0f;
                /* (premultiplied, as JUCE keeps it) */
                px[(size_t)y * (size_t)W + (size_t)x] = juce::PixelARGB(c8(a), c8(r * a), c8(g * a), c8(b * a));
            }
    };
    int nt = juce::jlimit(1, 16, (int)std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (int i = 1; i < nt; i++) pool.emplace_back(rows, H * i / nt, H * (i + 1) / nt);
    rows(0, H / nt);
    for (auto &th : pool) th.join();
    juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            auto *d = reinterpret_cast<juce::PixelARGB *>(bd.getPixelPointer(x, y));
            *d = px[(size_t)y * (size_t)W + (size_t)x];
        }
    return img;
}
} // namespace

/* the footswitch: the panel point under its axis at (0, 0); the picture covers x -40 .. 48, y -60 .. 46 */
static juce::Image traceFootswitch(float sc, bool down, int variant, juce::Colour under)
{
    const float drop = down ? 2.4f : 0.0f, rot = 0.2f + 0.33f * (float)(variant % 5);
    const juce::uint32 seed = 0xF5u + (juce::uint32)variant * 977u;
    auto map = [=](V3 p, int &id) {
        float best = 1e9f;
        float dw = sdCyl(p, 25.0f, 0.0f, 1.3f, 0.3f);
        if (dw < best) best = dw, id = 1;
        float cr = std::cos(rot), sr = std::sin(rot);
        float dh = sdHex(p.x * cr - p.y * sr, p.x * sr + p.y * cr, 19.0f);
        float dn = std::max(dh, std::fabs(p.z - 4.25f) - 2.95f);
        dn = std::max(dn, len2(p.x, p.y) + (p.z - 7.2f + 1.3f) * 1.1f - 21.6f);
        if (dn < best) best = dn, id = 2;
        if (p.z > 6.5f && p.z < 16.0f) {
            float thread = 0.45f * std::fabs(std::sin((p.z + std::atan2(p.y, p.x) * 0.16f) * 3.3f));
            float db = sdCyl(p, 13.0f - thread, 6.7f, 15.4f, 0.5f);
            if (db < best) best = db, id = 3;
        }
        float dr = sdCyl(p, 9.6f, 14.0f, 20.0f - drop, 0.3f);
        if (dr < best) best = dr, id = 4;
        float dc = sdCyl(p, 14.2f, 19.0f - drop, 34.0f - drop, 2.6f);
        if (dc < best) best = dc, id = 5;
        return best;
    };
    auto mat = [=](int id, V3 p, V3 n) {
        Mat m{ v3(0.88f, 0.86f, 0.81f), 1.0f, 0.1f, 0.0f };        /* nickel */
        if (id == 1) { m.rough = 0.34f; m.rings = n.z > 0.9f ? 0.15f : 0.0f; }
        else if (id == 2) {
            m.rough = 0.12f;
            /* the nut's corners and top edges rubbed by shoes: dull, a little darker */
            float rub = smooth(0.55f, 0.9f, vnz(p.x * 0.35f, p.y * 0.35f, seed)) * (n.z > 0.5f ? 1.0f : 0.5f);
            m.rough += 0.12f * rub; m.base = mul3(m.base, 1.0f - 0.05f * rub);
            if (n.z > 0.9f) m.rings = 0.1f;
        } else if (id == 3) { m.rough = 0.3f; m.base = mul3(m.base, 0.86f); }
        else if (id == 4) { m.base = v3(0.38f, 0.38f, 0.39f); m.rough = 0.22f; }
        else {
            /* the cap: polished, but its top dulled and scratched by shoes - many fine lines, a few deep, a scuffed patch */
            m.rough = 0.035f;
            if (n.z > 0.75f) {
                float fine = scratchesAt(p.x, p.y, seed, 30, 26.0f), deep = scratchesAt(p.x * 0.8f, p.y * 0.8f, seed + 9u, 4, 22.0f);
                float patch = smooth(0.35f, 0.8f, vnz(p.x * 0.16f + 3.0f, p.y * 0.16f, seed + 3u));
                m.rough += 0.08f * fine + 0.14f * patch + 0.22f * deep;
                m.base = mul3(m.base, 1.0f - 0.07f * fine - 0.15f * deep - 0.04f * patch);
                m.rings = 0.0f;
            } else {
                float rub = smooth(0.6f, 0.95f, vnz(std::atan2(p.y, p.x) * 3.0f, p.z * 0.4f, seed + 5u));
                m.rough += 0.18f * rub;
            }
        }
        return m;
    };
    return traceSolid(sc, -40.0f, -60.0f, 88.0f, 106.0f, 34.0f,
                      v3(under.getFloatRed(), under.getFloatGreen(), under.getFloatBlue()), map, mat);
}

/* a knob of radius R: the panel point under its axis at (0, 0); the picture covers x -R-14 .. R+20, y -R-0.62R-6 .. R+20 */
static juce::Image traceKnob(float sc, float R, int variant, float wear, juce::Colour under)
{
    const float Hk = 0.62f * R, ch = 0.11f * R, kr = 0.06f * R;
    const juce::uint32 seed = 0x4B0Bu + (juce::uint32)variant * 7919u;
    const int N = 36 + (int)(R * 0.6f);
    const float fade = 0.03f * hfl(hsh(variant, 1, 3u));            /* (some anodizing a little faded: greyer) */
    auto map = [=](V3 p, int &id) {
        float rr = len2(p.x, p.y);
        if (rr > R + 2.0f || p.z > Hk + 1.0f) { id = 0; return std::max(rr - R - 1.0f, p.z - Hk) + 0.5f; }
        /* the skirt, then the knurled side a hair narrower, the chamfer at the top */
        float ang = std::atan2(p.y, p.x);
        float inKnurl = smooth(0.2f * Hk, 0.26f * Hk, p.z) * (1.0f - smooth(Hk - ch - 0.12f * R, Hk - ch - 0.06f * R, p.z));
        float knurl = kr * (0.5f + 0.5f * std::cos(ang * (float)N)) * inKnurl;
        float rSide = R - (p.z > 0.2f * Hk ? 0.04f * R : 0.0f) - knurl;
        float dx = rr - rSide, dz1 = p.z - Hk, dz0 = -p.z;
        float d = std::max(dx, std::max(dz1, dz0));
        float cham = (rr + p.z - (R - ch + Hk)) * 0.7071f;
        d = std::max(d, cham);
        id = p.z > Hk - 0.02f && rr < R - ch - 0.02f ? 3 : (rr + p.z > R - ch + Hk - 0.25f ? 2 : 1);
        return d * 0.8f;
    };
    auto mat = [=](int id, V3 p, V3 n) {
        Mat m{ v3(0.16f + fade, 0.165f + fade, 0.18f + fade), 1.0f, 0.2f, 0.0f };   /* black anodized aluminium */
        float rr = len2(p.x, p.y);
        if (id == 2) {
            /* the diamond-cut chamfer: bare, bright; a nick or two */
            m.base = v3(0.95f, 0.95f, 0.97f); m.rough = 0.05f; m.lit = true;
            float nick = smooth(0.82f, 0.95f, vnz(std::atan2(p.y, p.x) * 6.0f, 1.0f, seed + 2u));
            m.rough += 0.3f * nick; m.base = mul3(m.base, 1.0f - 0.35f * nick);
        } else if (id == 3) {
            m.rough = 0.14f; m.rings = 0.12f;
            /* the top: shoe scratches through the anodizing (bright), more on the worn ones */
            float sc2 = 0.7f * scratchesAt(p.x, p.y, seed, 2 + (int)(9.0f * wear), R * 0.9f) * smooth(0.0f, 0.3f, wear + 0.1f);
            float scuff = smooth(0.6f - 0.3f * wear, 0.95f, vnz(p.x * 0.25f, p.y * 0.25f, seed + 4u)) * wear;
            m.base = add3(mul3(m.base, 1.0f - sc2), mul3(v3(0.75f, 0.76f, 0.78f), sc2 * 0.85f));
            m.rough += 0.2f * sc2 + 0.3f * scuff;
            m.base = add3(m.base, v3(0.05f * scuff, 0.05f * scuff, 0.05f * scuff));
            (void)rr;
        } else if (id == 1) {
            /* the knurl's ridges rubbed bright where shoes and fingers hit them */
            float ang = std::atan2(p.y, p.x);
            float ridge = std::pow(clamp01(0.5f + 0.5f * std::cos(ang * (float)N)), 6.0f);
            float where = smooth(0.35f, 0.85f, vnz(ang * 2.2f + 9.0f, p.z * 0.3f, seed + 6u));
            float bare = ridge * where * (0.25f + 0.75f * wear) * smooth(0.3f * Hk, 0.7f * Hk, p.z);
            m.base = add3(mul3(m.base, 1.0f - bare), mul3(v3(0.78f, 0.78f, 0.8f), bare));
            m.rough = 0.18f - 0.1f * bare;
        }
        return m;
    };
    return traceSolid(sc, -R - 14.0f, -R - Hk * 0.5f - 6.0f, 2.0f * R + 34.0f, 2.0f * R + Hk * 0.5f + 26.0f, Hk,
                      v3(under.getFloatRed(), under.getFloatGreen(), under.getFloatBlue()), map, mat);
}

/* ------------------------------------------------------------------------------------- the cache --- */
static std::map<juce::uint64, juce::Image> *cache = nullptr;
static juce::Image cached(juce::uint64 key, const std::function<juce::Image()> &make)
{
    if (cache == nullptr) cache = new std::map<juce::uint64, juce::Image>();
    if (auto it = cache->find(key); it != cache->end()) return it->second;
    auto img = make();
    (*cache)[key] = img;
    return img;
}
juce::Image toggle(int position, int positions, int variant, juce::Colour under, float sc)
{
    juce::uint64 key = 1ull << 60 | (juce::uint64)position << 48 | (juce::uint64)positions << 40 | (juce::uint64)variant << 32 | (juce::uint64)under.getARGB() >> 8 << 4 | (juce::uint64)(sc * 2.0f);
    return cached(key, [=] { return traceToggle(sc, position, positions, variant, under); });
}
juce::Image jack(int variant, juce::Colour under, float sc)
{
    juce::uint64 key = 2ull << 60 | (juce::uint64)variant << 32 | (juce::uint64)under.getARGB() >> 8 << 4 | (juce::uint64)(sc * 2.0f);
    return cached(key, [=] { return traceJack(sc, variant, under); });
}
juce::Image footswitch(bool down, int variant, juce::Colour under, float sc)
{
    juce::uint64 key = 3ull << 60 | (juce::uint64)(down ? 1 : 0) << 48 | (juce::uint64)variant << 32 | (juce::uint64)under.getARGB() >> 8 << 4 | (juce::uint64)(sc * 2.0f);
    return cached(key, [=] { return traceFootswitch(sc, down, variant, under); });
}
juce::Image knob(float R, int variant, float wear, juce::Colour under, float sc)
{
    juce::uint64 key = 4ull << 60 | (juce::uint64)(int)(R * 4) << 48 | (juce::uint64)(variant & 0xffff) << 32 | (juce::uint64)(int)(wear * 100) << 24 | (juce::uint64)(sc * 2.0f);
    (void)under;
    return cached(key, [=] { return traceKnob(sc, R, variant, wear, under); });
}
void release() { delete cache; cache = nullptr; }
} // namespace sr_metal
