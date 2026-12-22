/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
#include "dreck.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace drk
{
#define P(e, id, name, mn, mx, def, kind) {id, name, mn, mx, def, kind},
const ParamDef PARAMS[NPARAMS] = {
#include "params.inc"
};
#undef P

const char *const TYPE_NAMES[NTYPES] = {"SCREAM", "OD", "BLUES", "GOLD", "RODENT"};

int paramIndex(const char *id)
{
    for (int i = 0; i < NPARAMS; ++i)
        if (!std::strcmp(PARAMS[i].id, id))
            return i;
    return -1;
}

void paramText(int i, float v, char *out, int n)
{
    if (i < 0 || i >= NPARAMS) {
        std::snprintf(out, (size_t)n, "?");
        return;
    }
    if (PARAMS[i].kind == S) {
        std::snprintf(out, (size_t)n, "%s", v >= 0.5f ? "ON" : "OFF");
        return;
    }
    if (PARAMS[i].kind == K) {
        std::snprintf(out, (size_t)n, "%s", TYPE_NAMES[std::max(0, std::min(NTYPES - 1, (int)std::lround(v)))]);
        return;
    }
    if (i == LEVEL) {
        std::snprintf(out, (size_t)n, "%+.1f dB", v);
        return;
    }
    if (i == TONE) {
        std::snprintf(out, (size_t)n, v < 0.47f ? "DARK %.0f" : v > 0.53f ? "BRIGHT %.0f" : "FLAT", std::fabs(v - 0.5f) * 200.0f);
        return;
    }
    if (i == MASS) {
        std::snprintf(out, (size_t)n, v < 0.34f ? "LIGHT %.0f %%" : v < 0.67f ? "MEDIUM %.0f %%" : "HEAVY %.0f %%", v * 100.0f);
        return;
    }
    std::snprintf(out, (size_t)n, "%.0f %%", v * 100.0f);
}

namespace
{
constexpr float PI = 3.14159265358979f, TWO_PI = 6.28318530717959f;
constexpr int CR = 16;                       /* control rate */
/* 4x oversampling in two half-band stages (1.1: 2x left aliases only ~20 dB under the harmonics at full drive):
   47 taps between 1x and 2x, 33 between 2x and 4x; their delays up and down together: 46 at 2x + 32 at 4x = 31 */
constexpr int NHB = 47, NHB2 = 33;
constexpr int OSLAT = 31;                    /* (in the host's samples) */
constexpr float CEIL = 0.97f;                /* -0.3 dBFS: only a safety net, it must not squash the kick */
constexpr float LIM = 0.94f, KNEE = 0.92f;

inline float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
inline float ftanh(float x)
{
    x = clampf(x, -4.5f, 4.5f);
    const float x2 = x * x;
    return clampf(x * (27.0f + x2) / (27.0f + 9.0f * x2), -1.0f, 1.0f);
}
inline float logmap(float x, float lo, float hi) { return lo * std::pow(hi / lo, clampf(x, 0.0f, 1.0f)); }
inline float db(float d) { return std::pow(10.0f, d / 20.0f); }
inline float smooth01(float x) { x = clampf(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

struct Rng {
    uint32_t s = 0x9e3779b9u;
    float next()   /* -1..1 */
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (float)(int32_t)s * (1.0f / 2147483648.0f);
    }
};

/* a state-variable filter (topology-preserving): low, band (unity at the centre: k * band) and high at once */
struct Svf {
    float g = 0, k = 1.4142f, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0, lp = 0, bp = 0, hp = 0;
    void set(float fc, float q, float sr)
    {
        g = std::tan(PI * clampf(fc, 5.0f, 0.45f * sr) / sr);
        k = 1.0f / q;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    void run(float x)
    {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1;
        s2 = 2.0f * v2 - s2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }
    float band() const { return k * bp; }
    void clear() { s1 = s2 = lp = bp = hp = 0; }
};

struct OnePole {
    float a = 0, z = 0;
    void set(float fc, float sr) { a = 1.0f - std::exp(-TWO_PI * fc / sr); }
    float lp(float x) { return z += a * (x - z); }
    float hp(float x) { return x - lp(x); }
};

/* a Schroeder allpass (short): the decorrelator that throws the overtones out to the sides */
struct Allpass {
    std::vector<float> b;
    int w = 0;
    float g = 0.5f;
    void init(int len, float gain)
    {
        b.assign((size_t)std::max(1, len), 0.0f);
        w = 0;
        g = gain;
    }
    float run(float x)
    {
        const float d = b[(size_t)w];
        const float v = x + g * d;
        b[(size_t)w] = v;
        if (++w >= (int)b.size())
            w = 0;
        return d - g * v;
    }
    void clear() { std::fill(b.begin(), b.end(), 0.0f); }
};

/* the tape's wow: a short delay read at a moving, fractional point (cubic) */
struct WowLine {
    std::vector<float> b;
    int w = 0, mask = 0;
    void init(int n)
    {
        int s = 1;
        while (s < n)
            s <<= 1;
        b.assign((size_t)s, 0.0f);
        mask = s - 1;
        w = 0;
    }
    float run(float x, float delay)   /* delay in samples (>= 2) */
    {
        b[(size_t)w] = x;
        const float rp = (float)w - delay;
        const int i = (int)std::floor(rp);
        const float f = rp - (float)i;
        const float y0 = b[(size_t)((i - 1) & mask)], y1 = b[(size_t)(i & mask)], y2 = b[(size_t)((i + 1) & mask)],
                    y3 = b[(size_t)((i + 2) & mask)];
        w = (w + 1) & mask;
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    void clear() { std::fill(b.begin(), b.end(), 0.0f); }
};

/* a plain delay for the dry path (it waits for the wet) */
struct Fifo {
    std::vector<float> b;
    int p = 0;
    void init(int n) { b.assign((size_t)std::max(1, n), 0.0f), p = 0; }
    float run(float x)
    {
        const float y = b[(size_t)p];
        b[(size_t)p] = x;
        if (++p >= (int)b.size())
            p = 0;
        return y;
    }
    void clear() { std::fill(b.begin(), b.end(), 0.0f); }
};

/* a windowed-sinc half-band (Blackman-Harris), one history per channel; up: one sample in, two out; down: two in, one out */
template <int N> struct HalfBand {
    float h[N];
    float up_[2][2 * N] = {}, dn_[2][2 * N] = {};
    int uw = 0, dw = 0;
    HalfBand()
    {
        const int M = N - 1;
        float sum = 0.0f;
        for (int k = 0; k < N; ++k) {
            const float t = (float)k - 0.5f * (float)M;
            const float sinc = t == 0.0f ? 1.0f : std::sin(PI * 0.5f * t) / (PI * 0.5f * t);
            const float w = 0.35875f - 0.48829f * std::cos(TWO_PI * k / M) + 0.14128f * std::cos(2 * TWO_PI * k / M) -
                            0.01168f * std::cos(3 * TWO_PI * k / M);
            h[k] = sinc * w;
            sum += h[k];
        }
        for (float &c : h)
            c /= sum;
    }
    void clear()
    {
        std::memset(up_, 0, sizeof up_);
        std::memset(dn_, 0, sizeof dn_);
        uw = dw = 0;
    }
    void up(float a, float b, float *oa, float *ob)   /* (two samples out per channel) */
    {
        for (int ph = 0; ph < 2; ++ph) {
            up_[0][uw] = up_[0][uw + N] = ph == 0 ? 2.0f * a : 0.0f;
            up_[1][uw] = up_[1][uw + N] = ph == 0 ? 2.0f * b : 0.0f;
            uw = uw + 1 == N ? 0 : uw + 1;
            float sa = 0.0f, sb = 0.0f;
            const float *ha = up_[0] + uw, *hb = up_[1] + uw;
            for (int k = 0; k < N; ++k) {
                sa += ha[k] * h[k];
                sb += hb[k] * h[k];
            }
            oa[ph] = sa;
            ob[ph] = sb;
        }
    }
    void down(const float *ia, const float *ib, float &oa, float &ob)
    {
        for (int ph = 0; ph < 2; ++ph) {
            dn_[0][dw] = dn_[0][dw + N] = ia[ph];
            dn_[1][dw] = dn_[1][dw + N] = ib[ph];
            dw = dw + 1 == N ? 0 : dw + 1;
        }
        float sa = 0.0f, sb = 0.0f;
        const float *ha = dn_[0] + dw, *hb = dn_[1] + dw;
        for (int k = 0; k < N; ++k) {
            sa += ha[k] * h[k];
            sb += hb[k] * h[k];
        }
        oa = sa;
        ob = sb;
    }
};

/* one channel's tape and drive, at four times the host's rate */
struct Channel {
    Svf pre, de, bump, dip, warm, split, hump, focus;
    OnePole hyst, hfLoss, lfCut, dc, preHp, ratLp, hfPre, hfPost, ratBw1, ratBw2;
    Svf subL1, subL2, subH1, subH2;   /* (a Linkwitz-Riley 4th-order split: two Butterworths each way) */
    WowLine wow;
    float wowPh = 0, flutPh = 0, wowRnd = 0, wowRndT = 0;
    int wowCnt = 0;
    void clear()
    {
        pre.clear();
        de.clear();
        bump.clear();
        dip.clear();
        warm.clear();
        split.clear();
        hump.clear();
        focus.clear();
        hyst.z = hfLoss.z = lfCut.z = dc.z = preHp.z = ratLp.z = hfPre.z = hfPost.z = ratBw1.z = ratBw2.z = 0;
        subL1.clear();
        subL2.clear();
        subH1.clear();
        subH2.clear();
        wow.clear();
    }
};
}

enum { SCREAMT = 0, OD = 1, BLUES = 2, GOLD = 3, RODENT = 4 };

struct Engine::Impl {
    float sr = 48000.0f, osr = 96000.0f;
    float p[NPARAMS];
    Rng rng;

    /* the oversampling: a windowed-sinc half-band, cut at a quarter of the doubled rate */
    HalfBand<NHB> osA;    /* 1x <-> 2x */
    HalfBand<NHB2> osB;   /* 2x <-> 4x */

    Channel ch[2];
    Svf toneA[2], toneB[2];
    /* the spread: the mid split at 150 Hz, 700 Hz and 2.5 kHz; each band decorrelated out to the sides as wide as
       its place - the bass in the middle, the low mids a little, the mids halfway, the highs all the way out */
    Svf xo[3];
    Svf sideHp[2];             /* the side's bass, taken out (24 dB/oct at 160 Hz: the bass stays mono) */
    Allpass dec[NBANDS][2][3]; /* per band: one chain for the left, one for the right */
    /* the level match listens above 60 Hz: the head bump below it is meant to stay */
    OnePole agcHpIn[2], agcHpWet[2];
    Fifo dryOsL, dryOsR, dryAllL, dryAllR;

    /* the web */
    float x[NMASS] = {}, v[NMASS] = {}, outPos[NMASS] = {};
    float envF = 0, envS = 0;
    float collapseS = 0;
    bool collapseWas = false;

    /* smoothed values (targets set at control rate, followed per sample) */
    float tapeIn = 1, tapeInT = 1, hystAmt = 0, bias = 0, biasT = 0, gain = 1, gainT = 1, blend = 0, blendT = 0, wowD = 0,
          wowDT = 0, flutD = 0, flutDT = 0, webWow = 0, webWowT = 0, mixS = 1, levelS = 1, onS = 1;
    float bandW[NBANDS] = {}, bandWT[NBANDS] = {};
    float pres = 0, presT = 0;
    int type = 0;                 /* the drive type running now; a change ducks the wet for a moment, then swaps */
    float duck = 1.0f, duckT = 1.0f, gain2 = 1, gain2T = 1, gold = 0, goldT = 0, headroom = 0.3f;
    float bumpG = 0, warmG = 0, dipG = 0, focusG = 0, humpG = 0;
    float dnNow = 0, widthNow = 0;
    /* the level match */
    float pIn = 0, pWet = 0, agc = 1;
    /* the safety net */
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0, hfL = 0, hfR = 0, hfEnv = 0;
    int LA = 48, laPos = 0;
    std::vector<float> laL, laR;
    float limT = 1, limG = 1, limAtt = 0.08f, limRel = 0.0001f;

    int ctl = 0;
    int quiet = 0;
    bool asleep = false;
    float inPk = 0, outPk = 0;

    Impl()
    {
        for (int i = 0; i < NPARAMS; ++i)
            p[i] = PARAMS[i].def;
    }

    void prepare(double rate)
    {
        sr = (float)rate;
        osr = 4.0f * sr;
        for (auto &c : ch) {
            c.wow.init((int)(0.012f * osr) + 8);
            c.pre.set(3200.0f, 0.6f, osr);
            c.de.set(3200.0f, 0.6f, osr);
            c.bump.set(68.0f, 1.1f, osr);
            c.dip.set(150.0f, 1.4f, osr);
            c.warm.set(260.0f, 0.55f, osr);
            c.split.set(240.0f, 0.7071f, osr);
            for (Svf *f : {&c.subL1, &c.subL2, &c.subH1, &c.subH2})
                f->set(110.0f, 0.7071f, osr);
            c.hfPre.set(2500.0f, osr);
            c.hfPost.set(2500.0f, osr);
            c.hyst.set(1500.0f, osr);
            c.lfCut.set(22.0f, osr);
            c.dc.set(10.0f, osr);
        }
        static const int ap[2][3] = {{113, 337, 521}, {149, 293, 587}};   /* (at 48 kHz, primes, L and R apart) */
        for (int b = 0; b < NBANDS; ++b)
            for (int s = 0; s < 2; ++s)
                for (int k = 0; k < 3; ++k)
                    dec[b][s][k].init((int)std::lround((ap[s][k] + 37 * b) * sr / 48000.0f), 0.55f);
        xo[0].set(150.0f, 0.7071f, sr);
        xo[1].set(700.0f, 0.7071f, sr);
        xo[2].set(2500.0f, 0.7071f, sr);
        sideHp[0].set(160.0f, 0.5412f, sr);
        sideHp[1].set(160.0f, 1.3066f, sr);
        for (int c = 0; c < 2; ++c) {
            agcHpIn[c].set(60.0f, sr);
            agcHpWet[c].set(60.0f, sr);
        }
        LA = std::max(8, (int)std::lround(0.001 * sr));
        laL.assign((size_t)LA, 0.0f);
        laR.assign((size_t)LA, 0.0f);
        limAtt = 1.0f - std::exp(-4.0f / (float)LA);
        limRel = 1.0f - std::exp(-1.0f / (0.25f * sr));
        dryOsL.init(OSLAT);
        dryOsR.init(OSLAT);
        dryAllL.init(OSLAT + LA);
        dryAllR.init(OSLAT + LA);
        reset();
    }

    void reset()
    {
        osA.clear();
        osB.clear();
        for (auto &c : ch)
            c.clear();
        for (int c = 0; c < 2; ++c) {
            toneA[c].clear();
            toneB[c].clear();
            agcHpIn[c].z = agcHpWet[c].z = 0;
        }
        for (auto &f : xo)
            f.clear();
        sideHp[0].clear();
        sideHp[1].clear();
        for (auto &b : dec)
            for (auto &s : b)
                for (auto &a : s)
                    a.clear();
        dryOsL.clear();
        dryOsR.clear();
        dryAllL.clear();
        dryAllR.clear();
        for (int i = 0; i < NMASS; ++i)
            x[i] = v[i] = outPos[i] = 0.0f;
        envF = envS = 0;
        pIn = pWet = 0;
        agc = 1;
        dcL = dcR = dcxL = dcxR = hfL = hfR = hfEnv = 0;
        std::fill(laL.begin(), laL.end(), 0.0f);
        std::fill(laR.begin(), laR.end(), 0.0f);
        laPos = 0;
        limT = limG = 1;
        ctl = 0;
        quiet = 0;
        asleep = false;
        control(true);
    }

    /* PUSH, DRIVE, MASS and COLLAPSE as one number: how hard it is driven (0..1) */
    float driveAmount() const
    {
        const float push = p[PUSH];
        const float dn = p[DRIVE] * (0.35f + 0.65f * push) + 0.35f * push + 0.12f * p[MASS];
        return clampf(dn + 0.3f * collapseS, 0.0f, 1.0f);
    }

    void control(bool jump)
    {
        const float dt = (float)CR / sr;
        const bool col = p[COLLAPSE] >= 0.5f;
        collapseS += (col ? 1.0f - std::exp(-dt / 0.03f) : 1.0f - std::exp(-dt / 0.5f)) * ((col ? 1.0f : 0.0f) - collapseS);
        if (col && !collapseWas)
            for (int i = 0; i < NMASS; ++i)
                v[i] += 6.0f * rng.next();
        collapseWas = col;

        const float dn = driveAmount();
        const float chaos = std::max(clampf(p[CHAOS] * (0.55f + 0.45f * (p[PUSH] + 0.5f * dn)), 0.0f, 1.0f), collapseS);
        const float mass = p[MASS], tape = p[TAPE], age = p[AGE], push = p[PUSH];

        /* the web (as in COLLAPSE): Duffing springs, tied by CHAOS - chain, ring, star, mesh */
        const float f0 = logmap(1.0f - mass, 0.45f, 9.0f), w0 = TWO_PI * f0, w2 = w0 * w0;
        const float zeta = 0.07f + 0.3f * (1.0f - chaos);
        const float ring = smooth01((chaos - 0.15f) / 0.25f), star = smooth01((chaos - 0.4f) / 0.25f),
                    mesh = smooth01((chaos - 0.65f) / 0.25f);
        const float trans = clampf(envF / (envS + 1e-5f) - 1.15f, 0.0f, 2.5f) * (envS > 1e-4f ? 1.0f : 0.0f);
        const float kick = trans * (0.25f + 2.2f * chaos) * w0;
        static const float side[NMASS] = {1.0f, -0.8f, 0.6f, -1.0f, 0.75f};
        float F[NMASS];
        for (int i = 0; i < NMASS; ++i) {
            const float xi = x[i];
            float f = -w2 * (xi + 0.9f * xi * xi * xi) - 2.0f * zeta * w0 * v[i];
            auto tie = [&](int j, float k) { f += k * 0.7f * w2 * (x[j] - xi); };
            if (i > 0) tie(i - 1, 1.0f);
            if (i < NMASS - 1) tie(i + 1, 1.0f);
            if (i == 0) tie(NMASS - 1, ring);
            if (i == NMASS - 1) tie(0, ring);
            if (i == 0)
                for (int j = 2; j < NMASS - 1; ++j)
                    tie(j, star);
            else if (i >= 2 && i < NMASS - 1)
                tie(0, star);
            for (int j = 1; j < NMASS; ++j)
                if (i != 0 && std::abs(j - i) > 1)
                    tie(j, mesh);
            f += kick * side[i] * (1.0f + 0.35f * rng.next()) * 40.0f;
            f += 0.15f * chaos * w2 * rng.next();
            F[i] = f;
        }
        for (int i = 0; i < NMASS; ++i) {
            v[i] = clampf(v[i] + F[i] * dt, -60.0f, 60.0f);
            x[i] = clampf(x[i] + v[i] * dt, -3.0f, 3.0f);
            outPos[i] = ftanh(x[i]);
        }

        /* TAPE: first of all a tape machine. Hit harder with TAPE, PUSH and MASS; a little memory (hysteresis);
           the head bump at 68 Hz with its dip above; warmth round 260 Hz (the chest); the highs lost with AGE */
        tapeInT = db(2.0f + 12.0f * tape + 2.0f * push + 3.0f * mass);
        hystAmt = 0.15f + 0.3f * tape;
        bumpG = db(1.0f + 3.5f * tape + 2.0f * mass) - 1.0f;
        dipG = db(-0.5f - 1.0f * tape) - 1.0f;
        warmG = db(1.5f + 2.5f * tape + 1.5f * mass) - 1.0f;
        for (auto &c : ch)
            c.hfLoss.set(logmap(1.0f - 0.7f * age - 0.15f * tape, 6000.0f, 24000.0f), osr);
        wowDT = (0.00005f + 0.0011f * age * age) * osr;
        flutDT = (0.000015f + 0.00012f * age) * osr;
        webWowT = 0.0005f * chaos * osr;

        /* DRIVE: a modern take on the green screamer. The bass below 240 Hz goes round it, clean (only the tape's
           saturation); the rest gets the mid hump and a soft symmetric clip, blended in with the drive, so it lays
           a new carpet over the sound instead of flattening it. Turned up, it focuses: a resonant peak round 1 kHz,
           the dynamics evened out - as BA-55's filter bank does */
        /* the type: asked for -> duck the wet, swap when it is quiet, come back */
        const int want = std::max(0, std::min(NTYPES - 1, (int)std::lround(p[TYPE])));
        if (want != type) {
            duckT = 0.0f;
            if (duck < 0.02f || jump) {
                type = want;
                for (auto &c : ch) {
                    c.preHp.z = c.ratLp.z = c.ratBw1.z = c.ratBw2.z = 0.0f;
                    c.hump.clear();
                }
                duckT = 1.0f;
            }
        }
        const float web = std::exp(0.5f * chaos * std::sqrt(chaos) * outPos[0]);   /* (1.1: gentle at little CHAOS - calm on a bus) */
        static const float lo[NTYPES] = {2, 4, 1, 0, 8}, span[NTYPES] = {30, 32, 15, 28, 48};   /* (dB) */
        gainT = db(lo[type] + span[type] * dn + 5.0f * mass) * web;
        gain2T = db(1.0f + 15.0f * dn + 2.0f * mass);   /* (BLUES: the second stage) */
        goldT = smooth01(p[DRIVE] * 0.7f + 0.3f * dn);   /* (GOLD: how far the gain has turned the clean down, the dirty up) */
        headroom = 0.22f + 0.3f * dn;                    /* (GOLD: more gain, more headroom) */
        biasT = (type == OD ? 0.0f : 0.03f + 0.06f * mass) + 0.2f * chaos * std::sqrt(chaos) * outPos[1];
        blendT = type == SCREAMT ? clampf(0.2f + 0.85f * dn, 0.0f, 0.9f) * clampf(p[DRIVE] * 3.0f, 0.0f, 1.0f) : 1.0f;
        static const float humpHz[NTYPES] = {720, 820, 650, 1000, 1000}, preHz[NTYPES] = {20, 320, 70, 380, 55};
        humpG = type == SCREAMT ? 0.35f + 0.55f * dn : type == OD ? 0.7f + 0.6f * dn : type == BLUES ? 0.15f : type == GOLD ? 0.8f : 0.0f;
        focusG = db((type == RODENT ? 1.5f : 3.0f) * smooth01((dn - 0.2f) / 0.7f)) - 1.0f;
        for (auto &c : ch) {
            c.focus.set(900.0f + 300.0f * mass, 0.8f + 1.4f * dn, osr);
            c.hump.set(humpHz[type], type == OD ? 0.9f : 0.75f, osr);
            c.preHp.set(preHz[type], osr);
            c.ratLp.set(logmap(p[TONE], 450.0f, 20000.0f), osr);   /* (RODENT: the FILTER) */
            /* (RODENT: the op-amp's own bandwidth - the more gain, the earlier its highs fall away, so the top of a
               full-gain RAT is smooth instead of fizzy; two poles, from 20 kHz at little gain to ~2.2 kHz at all of it) */
            const float bw = clampf(1.4e6f / std::max(1.0f, gainT), 2200.0f, 20000.0f);
            c.ratBw1.set(bw, osr);
            c.ratBw2.set(bw * 1.6f, osr);
        }

        /* TONE: a tilt - the middle is open; left of it the highs roll off (down to 2.5 kHz), right of it a presence
           shelf comes up (+5 dB from 3 kHz); MASS darkens a touch */
        const float t = type == RODENT ? 0.5f : p[TONE];   /* (RODENT: TONE is its own FILTER, before; the tilt stays open) */
        const float fc = logmap(std::min(1.0f, t * 2.0f), 2500.0f, 21000.0f) * (1.0f - 0.12f * mass);
        presT = db(10.0f * std::max(0.0f, t - 0.5f)) - 1.0f;
        for (int c = 0; c < 2; ++c) {
            toneA[c].set(fc, 0.7071f, sr);
            toneB[c].set(3000.0f, 0.7071f, sr);
        }

        /* SPREAD: placed by frequency - bass in the middle, low mids a little, mids halfway, highs all the way out;
           how far grows with the drive; the web breathes in each band's width */
        const float amt = p[SPREAD] * (0.15f + 0.85f * std::pow(dn, 0.8f));
        static const float place[NBANDS] = {0.3f, 0.6f, 1.0f};
        for (int k = 0; k < NBANDS; ++k)
            bandWT[k] = clampf(amt * place[k] * (1.0f + 0.35f * chaos * outPos[k + 2]), 0.0f, 1.2f);
        if (jump) {
            tapeIn = tapeInT;
            gain = gainT;
            gain2 = gain2T;
            gold = goldT;
            duck = duckT;
            bias = biasT;
            blend = blendT;
            wowD = wowDT;
            flutD = flutDT;
            webWow = webWowT;
            for (int k = 0; k < NBANDS; ++k)
                bandW[k] = bandWT[k];
            pres = presT;
            mixS = p[MIX];
            levelS = db(p[LEVEL]);
            onS = p[ON] >= 0.5f ? 1.0f : 0.0f;
        }
        dnNow = dn;
        widthNow = clampf(amt, 0.0f, 1.0f);
    }

    /* one sample of one channel at 4x: tape, wow, drive */
    float runChannel(Channel &c, float in, float webW, int side, float apart)
    {
        /* the tape: pre-emphasis (the highs lifted before the tape, so they saturate first and come back softer), the
           saturation with a memory, de-emphasis (the same shelf taken back out) */
        c.pre.run(in);
        const float emph = 0.6f + 0.6f * p[TAPE];
        float s = (in + emph * c.pre.hp) * tapeIn - hystAmt * c.hyst.z;
        float y = ftanh(s + 0.06f) - ftanh(0.06f);
        c.hyst.lp(y);
        y *= 0.4f / std::max(0.05f, ftanh(tapeIn * 0.4f));     /* (a typical level comes out as loud as it went in: tape compresses, it doesn't just get louder) */
        c.lfCut.lp(y);
        y -= c.lfCut.z;                                         /* (below 22 Hz out) */
        c.de.run(y);
        y -= emph / (1.0f + emph) * c.de.hp;                    /* (de-emphasis: the lifted highs taken back) */
        c.bump.run(y);
        c.dip.run(y);
        c.warm.run(y);
        y += bumpG * c.bump.band() + dipG * c.dip.band() + warmG * c.warm.band();
        y = c.hfLoss.lp(y);
        /* wow and flutter; the two sides two slightly different machines only as far as SPREAD lets them */
        c.wowPh += 0.55f / osr;
        c.flutPh += 6.8f / osr;
        if (c.wowPh >= 1.0f) c.wowPh -= 1.0f;
        if (c.flutPh >= 1.0f) c.flutPh -= 1.0f;
        c.wowRnd += 0.00002f * (c.wowRndT - c.wowRnd);
        if (++c.wowCnt >= 9000) {
            c.wowCnt = 0;
            c.wowRndT = side ? ch[0].wowRndT + apart * (rng.next() - ch[0].wowRndT) : rng.next();
        }
        const float off = side * apart;
        const float dly = 8.0f + wowD * (1.0f + std::sin(TWO_PI * (c.wowPh + 0.37f * off)) + 0.6f * c.wowRnd) +
                          flutD * (1.0f + std::sin(TWO_PI * (c.flutPh + 0.29f * off))) +
                          webW * (1.0f + (side ? 1.0f - 2.0f * apart : 1.0f) * 0.8f * outPos[2]);
        y = c.wow.run(y, dly);

        return c.dc.hp(drive(c, y)) * duck;
    }

    /* the five clips, each scaled so a typical level comes out as loud as it went in */
    static float clipOD(float u) { return u > 0.0f ? 0.9f * ftanh(u * (1.0f / 0.9f)) : 0.5f * ftanh(u * 2.0f); }   /* (2 diodes up, 1 down) */
    static float clipBlues(float u) { return 1.4f * ftanh(u * (1.0f / 1.4f)); }                                    /* (2+2: soft, late) */
    static float clipGe(float u, float th) { return u / std::sqrt(1.0f + (u / th) * (u / th)); }                    /* (germanium: no knee) */
    static float clipRat(float u)                                                                                 /* (hard, symmetric) */
    {
        const float a = std::fabs(u), a2 = a * a;
        return u / std::sqrt(std::sqrt(1.0f + a2 * a2));
    }

    float drive(Channel &c, float yIn)
    {
        constexpr float REF = 0.3f;
        constexpr float PRE = 0.6f, POST = 0.45f;   /* (the highs into the clip -8 dB, half of that given back after) */
        /* the sub (below ~110 Hz) goes round the clip: an 808 stays an 808 (SCREAM has its own split at 240 Hz). The
           split is a 4th-order Linkwitz-Riley pair: low plus high is the input again (an allpass), 24 dB/oct each way */
        float sub = 0.0f, y = yIn;
        if (type != SCREAMT) {
            c.subL1.run(yIn);
            c.subL2.run(c.subL1.lp);
            c.subH1.run(yIn);
            c.subH2.run(c.subH1.hp);
            sub = c.subL2.lp;
            y = c.subH2.hp;
        }
        auto give = [&](float o) { return sub * (type == OD ? 0.8f : 1.0f) + o + POST * c.hfPost.hp(o); };
        /* fewer highs into the clip: less fizz, less aliasing (SCREAM does this on its own split below - each filter
           runs once a sample, or its corner slides) */
        const float x = type == SCREAMT ? 0.0f : c.preHp.hp(y - PRE * c.hfPre.hp(y));
        switch (type) {
        case OD: {   /* bass cut first, the mids focused, the feedback clip keeps a little of the clean */
            c.hump.run(x);
            const float v = x + humpG * c.hump.band();
            const float o = (clipOD(gain * v + bias) - clipOD(bias)) * (REF / std::max(0.05f, clipOD(gain * REF))) + 0.08f * v;
            c.focus.run(o);
            return give(o + focusG * c.focus.band());
        }
        case BLUES: {   /* two stages: the second leans back when the first is pushed */
            c.hump.run(x);
            const float v = x + humpG * c.hump.band();
            const float s1 = clipBlues(gain * v + bias) - clipBlues(bias);
            const float g2 = gain2 / (1.0f + 0.6f * std::fabs(s1));
            const float s2 = clipBlues(g2 * s1 * 0.5f);
            const float n = REF / std::max(0.05f, clipBlues(gain2 * 0.5f * clipBlues(gain * REF)));
            const float o = s2 * n;
            c.focus.run(o);
            return give(o + focusG * c.focus.band());
        }
        case GOLD: {   /* the clean path (all of it, bass included) and the dirty one, the gain mixing them */
            c.hump.run(x);
            const float v = x + humpG * c.hump.band();
            const float d = (clipGe(gain * v + bias, headroom) - clipGe(bias, headroom)) * (REF / std::max(0.05f, clipGe(gain * REF, headroom)));
            float o = y * (1.0f - 0.7f * gold) + d * (0.35f + 0.65f * gold);
            c.focus.run(o);
            return give(o + focusG * c.focus.band());
        }
        case RODENT: {   /* lots of gain, a hard clip, then the FILTER */
            const float xb = c.ratBw2.lp(c.ratBw1.lp(x));
            const float o = (clipRat(gain * xb + bias) - clipRat(bias)) * (REF / std::max(0.05f, clipRat(gain * REF)));
            const float f = c.ratLp.lp(o);
            c.focus.run(f);
            return give(f + focusG * c.focus.band());
        }
        default: {   /* SCREAM: the bass round it, the rest through the hump and the clip, blended in */
            c.split.run(y);
            const float low = c.split.lp, restIn = y - low;
            const float rest = restIn - PRE * c.hfPre.hp(restIn);
            c.hump.run(rest);
            const float pushed = rest + humpG * c.hump.band();
            const float norm = REF / std::max(0.05f, ftanh(gain * REF));
            const float ts = (ftanh(gain * pushed + bias) - ftanh(bias)) * norm;
            float mid = restIn + blend * (ts - rest);
            c.focus.run(mid);
            mid += focusG * c.focus.band();
            return low + mid + blend * POST * c.hfPost.hp(mid);
        }
        }
    }

    void process(const float *iL, const float *iR, float *oL, float *oR, int n)
    {
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
            pk = std::max(pk, std::max(std::fabs(iL[i]), std::fabs(iR[i])));
        quiet = pk < 1e-7f ? quiet + n : 0;
        if (quiet > (int)(0.5f * sr) && p[COLLAPSE] < 0.5f && collapseS < 0.001f) {
            if (!asleep) {
                reset();
                asleep = true;
                quiet = (int)sr;
            }
            std::fill(oL, oL + n, 0.0f);
            std::fill(oR, oR + n, 0.0f);
            inPk *= 0.9f;
            outPk *= 0.9f;
            return;
        }
        asleep = false;

        const float ps = 1.0f - std::exp(-1.0f / (0.02f * sr));
        const float pso = 1.0f - std::exp(-1.0f / (0.02f * osr));
        const float pdk = 1.0f - std::exp(-1.0f / (0.008f * osr));
        const float eFa = 1.0f - std::exp(-1.0f / (0.0008f * sr)), eFr = 1.0f - std::exp(-1.0f / (0.03f * sr)),
                    eSa = 1.0f - std::exp(-1.0f / (0.04f * sr)), eSr = 1.0f - std::exp(-1.0f / (0.3f * sr));
        const float pwA = 1.0f - std::exp(-1.0f / (1.0f * sr));
        const float agcA = 1.0f - std::exp(-1.0f / (0.7f * sr));
        const float hfA = 1.0f - std::exp(-TWO_PI * 5000.0f / sr), dcA = std::exp(-TWO_PI * 8.0f / sr);
        float ipk = 0.0f, opk = 0.0f;

        for (int i = 0; i < n; ++i) {
            if (ctl <= 0) {
                control(false);
                ctl = CR;
            }
            --ctl;
            const float a = iL[i], b = iR[i];
            ipk = std::max(ipk, std::max(std::fabs(a), std::fabs(b)));
            const float lvl = std::max(std::fabs(a), std::fabs(b));
            envF += (lvl > envF ? eFa : eFr) * (lvl - envF);
            envS += (lvl > envS ? eSa : eSr) * (lvl - envS);

            float wl = 0.0f, wr = 0.0f;
            const float apart = clampf(1.2f * bandW[2] + p[SPREAD] * 0.2f, 0.0f, 1.0f);
            float a2[2], b2[2], ya2[2], yb2[2];
            osA.up(a, b, a2, b2);
            for (int h = 0; h < 2; ++h) {
                float a4[2], b4[2], ya4[2], yb4[2];
                osB.up(a2[h], b2[h], a4, b4);
                for (int q = 0; q < 2; ++q) {
                    tapeIn += (tapeInT - tapeIn) * pso;
                    gain += (gainT - gain) * pso;
                    gain2 += (gain2T - gain2) * pso;
                    gold += (goldT - gold) * pso;
                    duck += (duckT - duck) * pdk;   /* (about 8 ms) */
                    bias += (biasT - bias) * pso;
                    blend += (blendT - blend) * pso;
                    wowD += (wowDT - wowD) * pso * 0.1f;
                    flutD += (flutDT - flutD) * pso * 0.1f;
                    webWow += (webWowT - webWow) * pso;
                    ya4[q] = runChannel(ch[0], a4[q], webWow, 0, apart);
                    yb4[q] = runChannel(ch[1], b4[q], webWow, 1, apart);
                }
                osB.down(ya4, yb4, ya2[h], yb2[h]);
            }
            osA.down(ya2, yb2, wl, wr);
            pres += (presT - pres) * ps;
            toneA[0].run(wl);
            toneA[1].run(wr);
            toneB[0].run(toneA[0].lp);
            toneB[1].run(toneA[1].lp);
            wl = toneA[0].lp + pres * toneB[0].hp;
            wr = toneA[1].lp + pres * toneB[1].hp;

            /* SPREAD: the mid stays as it is (the mono sum never changes); each band, decorrelated, goes into the side
               as wide as its place; the side's own bass taken out */
            const float M = 0.5f * (wl + wr);
            float Sd = 0.5f * (wl - wr);
            xo[0].run(M);
            xo[1].run(M);
            xo[2].run(M);
            const float bands[NBANDS] = {xo[1].lp - xo[0].lp, xo[2].lp - xo[1].lp, M - xo[2].lp};
            for (int k = 0; k < NBANDS; ++k) {
                bandW[k] += (bandWT[k] - bandW[k]) * ps;
                if (bandW[k] < 1e-4f)
                    continue;
                float dA = bands[k], dB = bands[k];
                for (int j = 0; j < 3; ++j) {
                    dA = dec[k][0][j].run(dA);
                    dB = dec[k][1][j].run(dB);
                }
                Sd += bandW[k] * 0.75f * (dA - dB);
            }
            sideHp[0].run(Sd);
            sideHp[1].run(sideHp[0].hp);
            Sd = sideHp[1].hp;
            wl = M + Sd;
            wr = M - Sd;

            /* the level match, above 60 Hz (the sub below it, the head bump, is left alone): as loud as what came in */
            const float dA0 = dryOsL.run(a), dB0 = dryOsR.run(b);
            const float ia = agcHpIn[0].hp(dA0), ib = agcHpIn[1].hp(dB0), wa = agcHpWet[0].hp(wl), wb = agcHpWet[1].hp(wr);
            pIn += pwA * (0.5f * (ia * ia + ib * ib) - pIn);
            pWet += pwA * (0.5f * (wa * wa + wb * wb) - pWet);
            /* (1.1: not a full match any more - three quarters of the difference in dB, over about a second, so more drive
               may get a little louder and nothing pumps) */
            if (pIn > 1e-7f && pWet > 1e-9f) {
                const float want = clampf(std::pow(pIn / pWet, 0.375f), 0.05f, 2.0f);
                agc += agcA * (want - agc);
            }
            wl *= agc;
            wr *= agc;

            mixS += (p[MIX] - mixS) * ps;
            levelS += (db(p[LEVEL]) - levelS) * ps;
            float ya = (wl * mixS + dA0 * (1.0f - mixS)) * levelS, yb = (wr * mixS + dB0 * (1.0f - mixS)) * levelS;

            /* the safety net: DC out, shrill highs ridden down, a 1 ms look-ahead limiter at -0.5 dBFS, a soft ceiling */
            float ta = dcA * (dcL + ya - dcxL);
            dcxL = ya;
            dcL = ta;
            float tb = dcA * (dcR + yb - dcxR);
            dcxR = yb;
            dcR = tb;
            hfL += hfA * (ta - hfL);
            hfR += hfA * (tb - hfR);
            const float hl = ta - hfL, hr = tb - hfR;
            const float hlev = std::max(std::fabs(hl), std::fabs(hr));
            hfEnv = hlev > hfEnv ? hfEnv + 0.01f * (hlev - hfEnv) : hfEnv * 0.9995f;
            const float hg = hfEnv > 0.35f ? 0.35f / hfEnv : 1.0f;
            ta = hfL + hl * hg;
            tb = hfR + hr * hg;
            const float pkk = std::max(std::fabs(ta), std::fabs(tb));
            const float need = pkk > LIM ? LIM / pkk : 1.0f;
            limT = need < limT ? need : limT + (1.0f - limT) * limRel;
            limG += (limT - limG) * limAtt;
            const float la = laL[(size_t)laPos], lb = laR[(size_t)laPos];
            laL[(size_t)laPos] = ta;
            laR[(size_t)laPos] = tb;
            if (++laPos >= LA)
                laPos = 0;
            auto soft = [](float s) {
                const float as = std::fabs(s);
                if (as < KNEE)
                    return s;
                const float y = KNEE + (CEIL - KNEE) * ftanh((as - KNEE) / (CEIL - KNEE));
                return s < 0.0f ? -y : y;
            };
            ta = soft(la * limG);
            tb = soft(lb * limG);

            const float dryA = dryAllL.run(a), dryB = dryAllR.run(b);
            onS += ((p[ON] >= 0.5f ? 1.0f : 0.0f) - onS) * ps;
            ta = ta * onS + dryA * (1.0f - onS);
            tb = tb * onS + dryB * (1.0f - onS);
            if (!std::isfinite(ta) || !std::isfinite(tb)) {
                reset();
                ta = tb = 0.0f;
            }
            oL[i] = ta;
            oR[i] = tb;
            opk = std::max(opk, std::max(std::fabs(ta), std::fabs(tb)));
        }
        inPk = std::max(ipk, inPk * 0.9f);
        outPk = std::max(opk, outPk * 0.9f);
    }
};

Engine::Engine() : d(new Impl) {}
Engine::~Engine() = default;
void Engine::prepare(double sampleRate, int) { d->prepare(sampleRate); }
void Engine::reset() { d->reset(); }
void Engine::setParam(int i, float v)
{
    if (i >= 0 && i < NPARAMS)
        d->p[i] = clampf(v, PARAMS[i].min, PARAMS[i].max);
}
float Engine::param(int i) const { return i >= 0 && i < NPARAMS ? d->p[i] : 0.0f; }
void Engine::process(const float *inL, const float *inR, float *outL, float *outR, int n) { d->process(inL, inR, outL, outR, n); }
int Engine::latency() const { return OSLAT + d->LA; }
bool Engine::sleeping() const { return d->asleep; }
float Engine::massPos(int i) const { return i >= 0 && i < NMASS ? d->outPos[i] : 0.0f; }
float Engine::bandWidth(int k) const { return k >= 0 && k < NBANDS ? clampf(d->bandW[k], 0.0f, 1.0f) : 0.0f; }
float Engine::drive() const { return d->dnNow; }
float Engine::width() const { return d->widthNow; }
float Engine::inLevel() const { return d->inPk; }
float Engine::outLevel() const { return d->outPk; }
}
