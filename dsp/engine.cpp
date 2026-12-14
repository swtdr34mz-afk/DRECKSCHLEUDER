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
constexpr int NHB = 47;                      /* the half-band filters' taps (2x up, 2x down) */
constexpr int OSLAT = NHB - 1;               /* their delay together, at 2x: 46 -> 23 at the host's rate */
constexpr float CEIL = 0.7f;                 /* -3.1 dBFS */
constexpr float LIM = 0.66f, KNEE = 0.67f;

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

/* one channel's tape and drive, at twice the host's rate */
struct Channel {
    Svf bump, mid;
    OnePole hyst, hfLoss, tight, dc;
    WowLine wow;
    float wowPh = 0, flutPh = 0, wowRnd = 0, wowRndT = 0;
    int wowCnt = 0;
    void clear()
    {
        bump.clear();
        mid.clear();
        hyst.z = hfLoss.z = tight.z = dc.z = 0;
        wow.clear();
    }
};
}

struct Engine::Impl {
    float sr = 48000.0f, osr = 96000.0f;
    float p[NPARAMS];
    Rng rng;

    /* the oversampling: a windowed-sinc half-band, cut at a quarter of the doubled rate */
    float hb[NHB];
    float upL[2 * NHB] = {}, upR[2 * NHB] = {}, dnL[2 * NHB] = {}, dnR[2 * NHB] = {};
    int upW = 0, dnW = 0;

    Channel ch[2];
    Svf toneA[2], toneB[2];
    /* the spread */
    Svf xo[3];                 /* the mid's crossovers: 150 Hz, 700 Hz, 2.5 kHz */
    Svf sideHp[2];             /* the side's bass, taken out (24 dB/oct at 160 Hz: the bass stays mono) */
    Allpass dec[2][3];         /* the decorrelators: one chain per side */
    /* the dry path waits for the wet (oversampling), then for the limiter */
    Fifo dryOsL, dryOsR, dryAllL, dryAllR;

    /* the web */
    float x[NMASS] = {}, v[NMASS] = {}, outPos[NMASS] = {}, outPrev[NMASS] = {};
    float pan[NBANDS] = {}, panS[NBANDS] = {};
    float envF = 0, envS = 0;
    float collapseS = 0;
    bool collapseWas = false;

    /* smoothed values (targets set at control rate, followed per sample) */
    float tapeIn = 1, tapeInT = 1, hystAmt = 0, bias = 0, biasT = 0, gain = 1, gainT = 1, wowD = 0, wowDT = 0, flutD = 0,
          flutDT = 0, webWow = 0, webWowT = 0, harmS = 0, harmT = 0, bandS = 0, bandT = 0, mixS = 1, levelS = 1, onS = 1;
    float dnNow = 0, widthNow = 0;
    /* the level match */
    float pIn = 0, pWet = 0, agc = 1;
    /* the hearing protection */
    float dcL = 0, dcR = 0, dcxL = 0, dcxR = 0, hfL = 0, hfR = 0, hfEnv = 0;
    int LA = 48, laPos = 0;
    std::vector<float> laL, laR;
    float limT = 1, limG = 1, limAtt = 0.08f, limRel = 0.0001f;

    int ctl = 0;
    int quiet = 0;             /* samples of silence in a row */
    bool asleep = false;
    float inPk = 0, outPk = 0;

    Impl()
    {
        for (int i = 0; i < NPARAMS; ++i)
            p[i] = PARAMS[i].def;
        const int M = NHB - 1;
        float sum = 0.0f;
        for (int k = 0; k < NHB; ++k) {
            const float t = (float)k - 0.5f * (float)M;
            const float sinc = t == 0.0f ? 1.0f : std::sin(PI * 0.5f * t) / (PI * 0.5f * t);
            const float w = 0.35875f - 0.48829f * std::cos(TWO_PI * k / M) + 0.14128f * std::cos(2 * TWO_PI * k / M) -
                            0.01168f * std::cos(3 * TWO_PI * k / M);
            hb[k] = sinc * w;
            sum += hb[k];
        }
        for (float &c : hb)
            c /= sum;
    }

    void prepare(double rate)
    {
        sr = (float)rate;
        osr = 2.0f * sr;
        for (auto &c : ch)
            c.wow.init((int)(0.012f * osr) + 8);
        const int ap[2][3] = {{113, 337, 521}, {149, 293, 587}};   /* (at 48 kHz: 2.4 .. 12 ms, primes, L and R apart) */
        for (int s = 0; s < 2; ++s)
            for (int k = 0; k < 3; ++k)
                dec[s][k].init((int)std::lround(ap[s][k] * sr / 48000.0f), 0.55f);
        xo[0].set(150.0f, 0.7071f, sr);
        xo[1].set(700.0f, 0.7071f, sr);
        xo[2].set(2500.0f, 0.7071f, sr);
        sideHp[0].set(160.0f, 0.5412f, sr);
        sideHp[1].set(160.0f, 1.3066f, sr);
        for (auto &c : ch) {
            c.tight.set(90.0f, osr);
            c.dc.set(12.0f, osr);
            c.hyst.set(1800.0f, osr);
        }
        LA = std::max(8, (int)std::lround(0.001 * sr));
        laL.assign((size_t)LA, 0.0f);
        laR.assign((size_t)LA, 0.0f);
        limAtt = 1.0f - std::exp(-4.0f / (float)LA);
        limRel = 1.0f - std::exp(-1.0f / (0.25f * sr));
        dryOsL.init(OSLAT / 2);
        dryOsR.init(OSLAT / 2);
        dryAllL.init(OSLAT / 2 + LA);
        dryAllR.init(OSLAT / 2 + LA);
        reset();
    }

    void reset()
    {
        std::memset(upL, 0, sizeof upL);
        std::memset(upR, 0, sizeof upR);
        std::memset(dnL, 0, sizeof dnL);
        std::memset(dnR, 0, sizeof dnR);
        upW = dnW = 0;
        for (auto &c : ch)
            c.clear();
        for (int c = 0; c < 2; ++c) {
            toneA[c].clear();
            toneB[c].clear();
        }
        for (auto &f : xo)
            f.clear();
        sideHp[0].clear();
        sideHp[1].clear();
        for (auto &s : dec)
            for (auto &a : s)
                a.clear();
        dryOsL.clear();
        dryOsR.clear();
        dryAllL.clear();
        dryAllR.clear();
        for (int i = 0; i < NMASS; ++i)
            x[i] = v[i] = outPos[i] = outPrev[i] = 0.0f;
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
        float dn = p[DRIVE] * (0.35f + 0.65f * push) + 0.35f * push + 0.12f * p[MASS];
        return clampf(dn + 0.3f * collapseS, 0.0f, 1.0f);
    }

    /* the control rate: the web, and the targets the per-sample values follow */
    void control(bool jump)
    {
        const float dt = (float)CR / sr;
        const bool col = p[COLLAPSE] >= 0.5f;
        /* COLLAPSE: in within 30 ms, out over half a second; the moment it is pressed, a kick into the web */
        collapseS += (col ? 1.0f - std::exp(-dt / 0.03f) : 1.0f - std::exp(-dt / 0.5f)) * ((col ? 1.0f : 0.0f) - collapseS);
        if (col && !collapseWas)
            for (int i = 0; i < NMASS; ++i)
                v[i] += 6.0f * rng.next();
        collapseWas = col;

        const float dn = driveAmount();
        const float chaos = std::max(clampf(p[CHAOS] * (0.55f + 0.45f * (p[PUSH] + 0.5f * dn)), 0.0f, 1.0f), collapseS);
        const float mass = p[MASS];

        /* the web: Duffing springs (they stiffen when stretched far: this is where it turns chaotic), coupled by
           CHAOS - a chain first, the ring closes, then a star round mass 0, then everyone with everyone */
        const float f0 = logmap(1.0f - mass, 0.45f, 9.0f), w0 = TWO_PI * f0, w2 = w0 * w0;
        const float zeta = 0.07f + 0.3f * (1.0f - chaos);
        const float ring = smooth01((chaos - 0.15f) / 0.25f), star = smooth01((chaos - 0.4f) / 0.25f),
                    mesh = smooth01((chaos - 0.65f) / 0.25f);
        /* the push: how far a hit stands out of the level around it (so it works at any input level) */
        const float trans = clampf(envF / (envS + 1e-5f) - 1.15f, 0.0f, 2.5f) * (envS > 1e-4f ? 1.0f : 0.0f);
        const float kick = trans * (0.25f + 2.2f * chaos) * w0;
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
            for (int j = 0; j < NMASS; ++j)
                if (std::abs(j - i) > 1 && !((i == 0 && j == NMASS - 1) || (j == 0 && i == NMASS - 1)) && i != 0 && j != 0)
                    tie(j, mesh);
            static const float side[NMASS] = {1.0f, -0.8f, 0.6f, -1.0f, 0.75f};   /* (each mass pushed its own way) */
            f += kick * side[i] * (1.0f + 0.35f * rng.next()) * 40.0f;
            f += 0.15f * chaos * w2 * rng.next();   /* (a little drift, so it breathes in the quiet) */
            F[i] = f;
        }
        for (int i = 0; i < NMASS; ++i) {
            v[i] = clampf(v[i] + F[i] * dt, -60.0f, 60.0f);
            x[i] = clampf(x[i] + v[i] * dt, -3.0f, 3.0f);
            outPrev[i] = jump ? ftanh(x[i]) : outPos[i];
            outPos[i] = ftanh(x[i]);
        }

        /* TAPE: hit harder with TAPE (and a little with MASS); its memory (hysteresis); the head bump; the highs lost */
        const float tape = p[TAPE], age = p[AGE];
        tapeInT = db(12.0f * tape + 4.0f * mass);
        hystAmt = 0.35f * tape;
        for (auto &c : ch) {
            c.bump.set(80.0f + 20.0f * (1.0f - mass), 0.9f, osr);
            c.hfLoss.set(logmap(1.0f - 0.7f * age - 0.25f * tape, 5500.0f, 22000.0f), osr);
            c.mid.set(720.0f, 0.7f, osr);
        }
        wowDT = (0.00005f + 0.0011f * age * age) * osr;     /* (samples at 2x) */
        flutDT = (0.000015f + 0.00012f * age) * osr;
        webWowT = 0.0006f * chaos * osr;

        /* DRIVE: 3..45 dB, MASS adds weight; the web leans on it (+-8 dB) and on the clipper's bias */
        gainT = db(3.0f + 42.0f * dn + 6.0f * mass) * std::exp(0.9f * chaos * outPos[0]);
        biasT = 0.06f + 0.12f * mass + 0.35f * chaos * outPos[1];

        /* TONE: dark .. bright, MASS darkens a little */
        const float fc = logmap(p[TONE], 1400.0f, 16000.0f) * (1.0f - 0.3f * mass);
        for (int c = 0; c < 2; ++c) {
            toneA[c].set(fc, 0.6f, sr);
            toneB[c].set(fc * 1.15f, 0.55f, sr);
        }

        /* SPREAD: the overtones out to the sides grow with the drive; past ~60 % the bands fly apart too */
        const float spread = p[SPREAD];
        harmT = spread * std::pow(dn, 0.8f);
        bandT = spread * smooth01((dn - 0.55f) / 0.45f) * (0.6f + 0.4f * chaos);
        static const float fan[NBANDS] = {-0.35f, 0.55f, -0.8f};
        pan[0] = clampf(fan[0] + 0.7f * outPos[2], -1.0f, 1.0f);
        pan[1] = clampf(fan[1] + 0.7f * outPos[3], -1.0f, 1.0f);
        pan[2] = clampf(fan[2] + 0.7f * outPos[4], -1.0f, 1.0f);
        if (jump) {
            tapeIn = tapeInT;
            gain = gainT;
            bias = biasT;
            wowD = wowDT;
            flutD = flutDT;
            webWow = webWowT;
            harmS = harmT;
            bandS = bandT;
            for (int k = 0; k < NBANDS; ++k)
                panS[k] = pan[k];
            mixS = p[MIX];
            levelS = db(p[LEVEL]);
            onS = p[ON] >= 0.5f ? 1.0f : 0.0f;
        }
        dnNow = dn;
        widthNow = clampf(harmT + bandT, 0.0f, 1.0f);
    }

    /* one sample of one channel at 2x: tape, wow, drive */
    float runChannel(Channel &c, float in, float webW, int side, float apart)
    {
        /* the tape: driven into a saturation that remembers a little of where it was (hysteresis) */
        float s = in * tapeIn;
        s = s - hystAmt * c.hyst.z;
        float y = ftanh(s + 0.04f) - ftanh(0.04f);
        c.hyst.lp(y);
        y /= std::sqrt(tapeIn);   /* (half the gain back: the tape compresses, it doesn't just get louder) */
        c.bump.run(y);
        y += (db(1.5f + 3.5f * p[TAPE] + 2.0f * p[MASS]) - 1.0f) * c.bump.band();
        y = c.hfLoss.lp(y);
        /* wow (slow, a little random) and flutter, the two sides apart */
        c.wowPh += 0.55f / osr;
        c.flutPh += 6.8f / osr;
        if (c.wowPh >= 1.0f) c.wowPh -= 1.0f;
        if (c.flutPh >= 1.0f) c.flutPh -= 1.0f;
        c.wowRnd += 0.00002f * (c.wowRndT - c.wowRnd);
        if (++c.wowCnt >= 9000) {   /* (a new random target; the right side wanders off only as far as SPREAD lets it) */
            c.wowCnt = 0;
            c.wowRndT = side ? ch[0].wowRndT + apart * (rng.next() - ch[0].wowRndT) : rng.next();
        }
        /* (the two sides are two slightly different machines only as far as SPREAD goes: at 0 a mono input stays mono) */
        const float off = side * apart;
        const float dly = 8.0f + wowD * (1.0f + std::sin(TWO_PI * (c.wowPh + 0.37f * off)) + 0.6f * c.wowRnd) +
                          flutD * (1.0f + std::sin(TWO_PI * (c.flutPh + 0.29f * off))) +
                          webW * (1.0f + (side ? 1.0f - 2.0f * apart : 1.0f) * 0.8f * outPos[2]);
        y = c.wow.run(y, dly);
        /* the drive: the low end tightened, a hump in the mids, an asymmetric clipper */
        float t = c.tight.hp(y);
        c.mid.run(t);
        t += 1.1f * c.mid.band();
        const float u = gain * t + bias;
        float o = u > 0.0f ? ftanh(u) : ftanh(1.35f * u) * (1.0f / 1.2f);
        o -= ftanh(bias);
        return c.dc.hp(o);
    }

    void process(const float *iL, const float *iR, float *oL, float *oR, int n)
    {
        /* asleep: silence in for half a second, everything decayed -> silence out, nothing computed */
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
            pk = std::max(pk, std::max(std::fabs(iL[i]), std::fabs(iR[i])));
        quiet = pk < 1e-7f ? quiet + n : 0;
        if (quiet > (int)(0.5f * sr) && p[COLLAPSE] < 0.5f && collapseS < 0.001f) {
            if (!asleep) {
                reset();
                asleep = true;
                quiet = (int)sr;   /* (reset() cleared it) */
            }
            std::fill(oL, oL + n, 0.0f);
            std::fill(oR, oR + n, 0.0f);
            inPk *= 0.9f;
            outPk *= 0.9f;
            return;
        }
        asleep = false;

        const float ps = 1.0f - std::exp(-1.0f / (0.02f * sr));     /* (20 ms glides) */
        const float pso = 1.0f - std::exp(-1.0f / (0.02f * osr));
        const float pan_s = 1.0f - std::exp(-1.0f / (0.008f * sr));
        const float eFa = 1.0f - std::exp(-1.0f / (0.0008f * sr)), eFr = 1.0f - std::exp(-1.0f / (0.03f * sr)),
                    eSa = 1.0f - std::exp(-1.0f / (0.04f * sr)), eSr = 1.0f - std::exp(-1.0f / (0.3f * sr));
        const float pwA = 1.0f - std::exp(-1.0f / (0.35f * sr));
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
            /* the web's ears: a fast and a slow envelope of the input */
            const float lvl = std::max(std::fabs(a), std::fabs(b));
            envF += (lvl > envF ? eFa : eFr) * (lvl - envF);
            envS += (lvl > envS ? eSa : eSr) * (lvl - envS);

            /* up to 2x (zero-stuffed, half-band), tape and drive, back down */
            float wl = 0.0f, wr = 0.0f;
            for (int ph = 0; ph < 2; ++ph) {
                upL[upW] = upL[upW + NHB] = ph == 0 ? 2.0f * a : 0.0f;
                upR[upW] = upR[upW + NHB] = ph == 0 ? 2.0f * b : 0.0f;
                upW = upW + 1 == NHB ? 0 : upW + 1;
                float ul = 0.0f, ur = 0.0f;
                const float *hl = upL + upW, *hr = upR + upW;
                for (int k = 0; k < NHB; ++k) {
                    ul += hl[k] * hb[k];
                    ur += hr[k] * hb[k];
                }
                tapeIn += (tapeInT - tapeIn) * pso;
                gain += (gainT - gain) * pso;
                bias += (biasT - bias) * pso;
                wowD += (wowDT - wowD) * pso * 0.1f;
                flutD += (flutDT - flutD) * pso * 0.1f;
                webWow += (webWowT - webWow) * pso;
                const float apart = clampf(1.5f * harmS + p[SPREAD] * 0.3f, 0.0f, 1.0f);
                const float yl = runChannel(ch[0], ul, webWow, 0, apart), yr = runChannel(ch[1], ur, webWow, 1, apart);
                dnL[dnW] = dnL[dnW + NHB] = yl;
                dnR[dnW] = dnR[dnW + NHB] = yr;
                dnW = dnW + 1 == NHB ? 0 : dnW + 1;
                if (ph == 1) {
                    const float *dl = dnL + dnW, *dr = dnR + dnW;
                    for (int k = 0; k < NHB; ++k) {
                        wl += dl[k] * hb[k];
                        wr += dr[k] * hb[k];
                    }
                }
            }
            /* TONE */
            toneA[0].run(wl);
            toneB[0].run(toneA[0].lp);
            toneA[1].run(wr);
            toneB[1].run(toneA[1].lp);
            wl = toneB[0].lp;
            wr = toneB[1].lp;

            /* SPREAD: the mid split into the mono bass and three bands; the overtones (the top bands) decorrelated
               out to the sides; the bands themselves placed by the web (L = M (1 + p), R = M (1 - p): the mono
               sum never changes); the side's own bass taken out */
            harmS += (harmT - harmS) * ps;
            bandS += (bandT - bandS) * ps;
            const float M = 0.5f * (wl + wr);
            float Sd = 0.5f * (wl - wr);
            xo[0].run(M);
            xo[1].run(M);
            xo[2].run(M);
            const float b1 = xo[1].lp - xo[0].lp, b2 = xo[2].lp - xo[1].lp, b3 = M - xo[2].lp;
            const float top = b2 + 1.3f * b3;
            float dA = top, dB = top;
            for (int k = 0; k < 3; ++k) {
                dA = dec[0][k].run(dA);
                dB = dec[1][k].run(dB);
            }
            Sd += harmS * 0.6f * (dA - dB);
            const float bands[NBANDS] = {b1, b2, b3};
            for (int k = 0; k < NBANDS; ++k) {
                panS[k] += (pan[k] - panS[k]) * pan_s;
                Sd += bandS * panS[k] * bands[k];
            }
            sideHp[0].run(Sd);
            sideHp[1].run(sideHp[0].hp);
            Sd = sideHp[1].hp;
            wl = M + Sd;
            wr = M - Sd;

            /* the level match: the wet as loud as what came in (more drive is more dirt, not more volume) */
            const float dA0 = dryOsL.run(a), dB0 = dryOsR.run(b);
            pIn += pwA * (0.5f * (dA0 * dA0 + dB0 * dB0) - pIn);
            pWet += pwA * (0.5f * (wl * wl + wr * wr) - pWet);
            if (pIn > 1e-7f && pWet > 1e-9f) {
                const float want = clampf(std::sqrt(pIn / pWet), 0.05f, 2.0f);
                agc += 0.0004f * (want - agc);
            }
            wl *= agc;
            wr *= agc;

            mixS += (p[MIX] - mixS) * ps;
            levelS += (db(p[LEVEL]) - levelS) * ps;
            float ya = (wl * mixS + dA0 * (1.0f - mixS)) * levelS, yb = (wr * mixS + dB0 * (1.0f - mixS)) * levelS;

            /* hearing protection: DC out, shrill highs ridden down, a 1 ms look-ahead limiter, a soft ceiling */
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
            const float hg = hfEnv > 0.3f ? 0.3f / hfEnv : 1.0f;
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

            /* ON: the footswitch, a 20 ms crossfade to the untouched input (as late as the wet, so no phase jump) */
            const float dryA = dryAllL.run(a), dryB = dryAllR.run(b);
            onS += ((p[ON] >= 0.5f ? 1.0f : 0.0f) - onS) * ps;
            ta = ta * onS + dryA * (1.0f - onS);
            tb = tb * onS + dryB * (1.0f - onS);
            if (!std::isfinite(ta) || !std::isfinite(tb)) {   /* broken numbers: silence, a clean restart */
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
int Engine::latency() const { return OSLAT / 2 + d->LA; }
bool Engine::sleeping() const { return d->asleep; }
float Engine::massPos(int i) const { return i >= 0 && i < NMASS ? d->outPos[i] : 0.0f; }
float Engine::bandPan(int k) const { return k >= 0 && k < NBANDS ? clampf(d->panS[k] * std::min(1.0f, d->bandS * 2.0f), -1.0f, 1.0f) : 0.0f; }
float Engine::drive() const { return d->dnNow; }
float Engine::width() const { return d->widthNow; }
float Engine::inLevel() const { return d->inPk; }
float Engine::outLevel() const { return d->outPk; }
}
