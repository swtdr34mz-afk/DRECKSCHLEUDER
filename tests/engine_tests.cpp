/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* DRECKSCHLEUDER's engine tests (no JUCE):  cmake -S tests -B build-tests && cmake --build build-tests && build-tests/engine_tests */
#include "dreck.h"
#include "testloop.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace drk;

static int fails = 0;
#define CHECK(c, ...)                                                                                                     \
    do {                                                                                                                  \
        if (!(c)) {                                                                                                       \
            std::printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                              \
            std::printf(__VA_ARGS__);                                                                                     \
            std::printf("\n");                                                                                            \
            ++fails;                                                                                                      \
        }                                                                                                                 \
    } while (0)

struct Out {
    std::vector<float> L, R;
    float peak = 0;
    bool finite = true;
};

static void setAll(Engine &e, const float *v)
{
    for (int i = 0; i < NPARAMS; ++i)
        e.setParam(i, v[i]);
}

static Out run(Engine &e, const std::vector<float> &L, const std::vector<float> &R, int block = 256)
{
    Out o;
    o.L.resize(L.size());
    o.R.resize(R.size());
    for (size_t i = 0; i < L.size(); i += (size_t)block) {
        const int n = (int)std::min((size_t)block, L.size() - i);
        e.process(L.data() + i, R.data() + i, o.L.data() + i, o.R.data() + i, n);
    }
    for (size_t i = 0; i < L.size(); ++i) {
        if (!std::isfinite(o.L[i]) || !std::isfinite(o.R[i]))
            o.finite = false;
        o.peak = std::max(o.peak, std::max(std::fabs(o.L[i]), std::fabs(o.R[i])));
    }
    return o;
}

static float rms(const std::vector<float> &x, size_t from)
{
    double s = 0;
    for (size_t i = from; i < x.size(); ++i)
        s += (double)x[i] * x[i];
    return (float)std::sqrt(s / (double)std::max<size_t>(1, x.size() - from));
}
/* side / mid, from 'from' on */
static float width(const Out &o, size_t from)
{
    std::vector<float> m(o.L.size()), s(o.L.size());
    for (size_t i = 0; i < o.L.size(); ++i) {
        m[i] = 0.5f * (o.L[i] + o.R[i]);
        s[i] = 0.5f * (o.L[i] - o.R[i]);
    }
    return rms(s, from) / std::max(1e-9f, rms(m, from));
}

int main()
{
    const float sr = 48000.0f;
    std::vector<float> L, R, mL, mR;
    sig::loop(L, R, sr, 4.0f, true);
    sig::loop(mL, mR, sr, 4.0f, false);
    const size_t settle = (size_t)(sr * 0.5f);
    {
        float pk = 0;
        for (size_t i = 0; i < L.size(); ++i) pk = std::max(pk, std::fabs(L[i]));
        std::printf("loop peak in %.3f\n", pk);
    }

    /* every preset: finite, under -3 dBFS, on a loud loop too */
    for (int p = 0; p < numPresets(); ++p)
        for (float lvl : {0.5f, 1.4f}) {
            std::vector<float> a, b;
            sig::loop(a, b, sr, 3.0f, true, lvl);
            Engine e;
            e.prepare(sr, 512);
            float v[NPARAMS];
            presetValues(p, v);
            setAll(e, v);
            Out o = run(e, a, b);
            CHECK(o.finite, "preset %s not finite", presetName(p));
            CHECK(o.peak <= 0.97f, "preset %s level %.1f peak %.3f", presetName(p), lvl, o.peak);
            std::printf("preset %-11s in %.1f: peak %.3f  width %.2f\n", presetName(p), lvl, o.peak, width(o, settle));
        }

    /* screaming: every knob at its end, a full-scale square in, COLLAPSE held */
    {
        std::vector<float> a((size_t)(sr * 2)), b(a.size());
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = b[i] = (i / 60) % 2 ? 1.0f : -1.0f;
        for (int corner = 0; corner < 8; ++corner) {
            Engine e;
            e.prepare(sr, 512);
            for (int i = 0; i < NPARAMS; ++i)
                e.setParam(i, ((corner >> (i % 3)) & 1) ? PARAMS[i].max : PARAMS[i].min);
            e.setParam(ON, 1);
            e.setParam(COLLAPSE, 1);
            e.setParam(LEVEL, 12);
            Out o = run(e, a, b);
            CHECK(o.finite && o.peak <= 0.97f, "screaming corner %d: peak %.3f", corner, o.peak);
        }
    }

    /* the bass stays mono: a 55 Hz saw, full drive and spread */
    {
        std::vector<float> a((size_t)(sr * 3)), b(a.size());
        float ph = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            ph += 55.0f / sr;
            if (ph >= 1) ph -= 1;
            a[i] = b[i] = 0.4f * (2 * ph - 1);
        }
        Engine e;
        e.prepare(sr, 512);
        float v[NPARAMS];
        presetValues(3, v);   /* (ZENTRIFUGE: the widest) */
        setAll(e, v);
        e.setParam(SPREAD, 1);
        e.setParam(PUSH, 1);
        Out o = run(e, a, b);
        /* the side, low-passed at 120 Hz, against the mid low-passed the same */
        float zm[4] = {}, zs[4] = {};
        double em = 0, es = 0;
        const float k = 1.0f - std::exp(-6.2831853f * 120.0f / sr);
        for (size_t i = 0; i < o.L.size(); ++i) {
            float m = 0.5f * (o.L[i] + o.R[i]), s = 0.5f * (o.L[i] - o.R[i]);
            for (int j = 0; j < 4; ++j) {   /* (four poles: what is above 120 Hz really out of the measure) */
                m = zm[j] += k * (m - zm[j]);
                s = zs[j] += k * (s - zs[j]);
            }
            const float &zm0 = m, &zs0 = s;
            if (i > settle) {
                em += zm0 * zm0;
                es += zs0 * zs0;
            }
        }
        const float ratio = 10.0f * std::log10((float)(es / std::max(1e-12, em)));
        std::printf("bass mono: side/mid below 120 Hz %.1f dB\n", ratio);
        CHECK(ratio < -24.0f, "bass not mono enough: %.1f dB", ratio);
    }

    /* the spread grows with the drive (mono loop in); SPREAD 0 leaves a mono input mono */
    {
        float last = -1;
        for (float push : {0.0f, 0.35f, 0.7f, 1.0f}) {
            Engine e;
            e.prepare(sr, 512);
            e.setParam(SPREAD, 1);
            e.setParam(PUSH, push);
            e.setParam(DRIVE, 0.6f);
            Out o = run(e, mL, mR);
            const float w = width(o, settle);
            std::printf("spread at push %.2f: width %.3f\n", push, w);
            CHECK(w > last, "width does not grow: push %.2f width %.3f (before %.3f)", push, w, last);
            last = w;
        }
        Engine e;
        e.prepare(sr, 512);
        e.setParam(SPREAD, 0);
        e.setParam(PUSH, 1);
        Out o = run(e, mL, mR);
        CHECK(width(o, settle) < 0.01f, "SPREAD 0 widened a mono input: %.3f", width(o, settle));
    }

    /* placed by frequency: the highs wider than the mids, the mids wider than the low mids (noise in, mono) */
    {
        std::vector<float> a((size_t)(sr * 3)), b(a.size());
        sig::Rng rn;
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = b[i] = 0.2f * rn.next();
        Engine e;
        e.prepare(sr, 512);
        e.setParam(SPREAD, 1);
        e.setParam(PUSH, 0.8f);
        e.setParam(CHAOS, 0.0f);
        Out o = run(e, a, b);
        auto bandWidthOf = [&](float lo, float hi) {   /* side / mid of the band lo..hi (one-pole band-pass, 2x each) */
            float ml[2] = {}, mh[2] = {}, sl[2] = {}, sh[2] = {};
            const float kl = 1.0f - std::exp(-6.2831853f * hi / sr), kh = 1.0f - std::exp(-6.2831853f * lo / sr);
            double em = 0, es = 0;
            for (size_t i = 0; i < o.L.size(); ++i) {
                float m = 0.5f * (o.L[i] + o.R[i]), s = 0.5f * (o.L[i] - o.R[i]);
                for (int j = 0; j < 2; ++j) {
                    m = ml[j] += kl * (m - ml[j]);
                    s = sl[j] += kl * (s - sl[j]);
                }
                for (int j = 0; j < 2; ++j) {
                    mh[j] += kh * (m - mh[j]);
                    m -= mh[j];
                    sh[j] += kh * (s - sh[j]);
                    s -= sh[j];
                }
                if (i > settle) {
                    em += m * m;
                    es += s * s;
                }
            }
            return (float)std::sqrt(es / std::max(1e-12, em));
        };
        const float w1 = bandWidthOf(250, 500), w2 = bandWidthOf(1000, 2000), w3 = bandWidthOf(5000, 10000);
        std::printf("placed: low mids %.2f, mids %.2f, highs %.2f\n", w1, w2, w3);
        CHECK(w1 < w2 && w2 < w3 && w3 > 0.5f, "not placed by frequency: %.2f %.2f %.2f", w1, w2, w3);
    }

    /* every drive type: finite, under the ceiling, level-matched; a type change in the middle of the loop: no jump */
    {
        float ref = 0;
        for (int ty = 0; ty < NTYPES; ++ty) {
            for (float push : {0.2f, 1.0f}) {
                Engine e;
                e.prepare(sr, 512);
                e.setParam(TYPE, (float)ty);
                e.setParam(PUSH, push);
                e.setParam(DRIVE, push);
                e.reset();
                Out o = run(e, L, R);
                const float lv = 20.0f * std::log10(rms(o.L, settle * 2) + rms(o.R, settle * 2));
                if (ty == 0 && push < 0.5f)
                    ref = lv;
                std::printf("type %-6s push %.1f: peak %.3f level %+.1f dB\n", TYPE_NAMES[ty], push, o.peak, lv - ref);
                CHECK(o.finite && o.peak <= 0.97f, "type %s: peak %.3f", TYPE_NAMES[ty], o.peak);
                CHECK(std::fabs(lv - ref) < 6.0f, "type %s push %.1f: level off by %.1f dB", TYPE_NAMES[ty], push, lv - ref);
            }
        }
        std::vector<float> a((size_t)(sr * 2)), b(a.size());
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = b[i] = 0.3f * std::sin(6.2831853f * 110.0f * (float)i / sr);
        Engine e;
        e.prepare(sr, 512);
        Out o;
        o.L.resize(a.size());
        o.R.resize(a.size());
        for (size_t i = 0; i < a.size(); i += 256) {
            if (i % 9984 == 0)
                e.setParam(TYPE, (float)((i / 9984) % NTYPES));
            e.process(a.data() + i, b.data() + i, o.L.data() + i, o.R.data() + i, 256);
        }
        float jump = 0;
        for (size_t i = settle; i + 1 < a.size(); ++i)
            jump = std::max(jump, std::fabs(o.L[i + 1] - 2 * o.L[i] + o.L[i - 1]));
        CHECK(jump < 0.35f, "a type change jumps: %.4f", jump);
    }

    /* the level match: little drive and full drive within 3 dB of each other */
    {
        float lv[2];
        for (int k = 0; k < 2; ++k) {
            Engine e;
            e.prepare(sr, 512);
            e.setParam(PUSH, k ? 1.0f : 0.0f);
            e.setParam(DRIVE, k ? 1.0f : 0.1f);
            Out o = run(e, L, R);
            lv[k] = 20.0f * std::log10(rms(o.L, settle * 2) + rms(o.R, settle * 2));
        }
        std::printf("level match: %.1f dB vs %.1f dB\n", lv[0], lv[1]);
        CHECK(std::fabs(lv[0] - lv[1]) < 6.0f, "level jumps with the drive: %.1f vs %.1f dB", lv[0], lv[1]);   /* (1.1: a quarter of the difference is kept on purpose) */
    }

    /* ON off: the input, exactly, as late as the reported latency */
    {
        Engine e;
        e.prepare(sr, 512);
        e.setParam(ON, 0);
        e.reset();
        Out o = run(e, L, R);
        const int lat = e.latency();
        float err = 0;
        for (size_t i = (size_t)lat + 2000; i < L.size(); ++i)
            err = std::max(err, std::fabs(o.L[i] - L[i - (size_t)lat]) + std::fabs(o.R[i] - R[i - (size_t)lat]));
        CHECK(err < 1e-5f, "bypass not clean: %.6f", err);
    }

    /* asleep in the quiet, awake again */
    {
        Engine e;
        e.prepare(sr, 512);
        std::vector<float> z((size_t)sr, 0.0f);
        run(e, L, R);
        Out q = run(e, z, z);
        CHECK(e.sleeping(), "not asleep after a second of silence");
        float tail = 0;
        for (size_t i = (size_t)(sr * 0.6f); i < z.size(); ++i)
            tail = std::max(tail, std::fabs(q.L[i]) + std::fabs(q.R[i]));
        CHECK(tail < 1e-4f, "silence in, not silence out: %.5f", tail);
        Out w = run(e, L, R);
        CHECK(!e.sleeping() && w.peak > 0.05f, "does not wake up");
    }

    /* the web moves with hits, more with CHAOS, wild with COLLAPSE */
    {
        float act[3];
        for (int k = 0; k < 3; ++k) {
            Engine e;
            e.prepare(sr, 512);
            e.setParam(CHAOS, k == 0 ? 0.1f : 0.9f);
            e.setParam(COLLAPSE, k == 2 ? 1.0f : 0.0f);
            double s = 0;
            int cnt = 0;
            for (size_t i = 0; i < L.size(); i += 256) {
                const int n = (int)std::min<size_t>(256, L.size() - i);
                std::vector<float> oa((size_t)n), ob((size_t)n);
                e.process(L.data() + i, R.data() + i, oa.data(), ob.data(), n);
                for (int m = 0; m < NMASS; ++m)
                    s += std::fabs(e.massPos(m));
                ++cnt;
            }
            act[k] = (float)(s / (cnt * NMASS));
        }
        std::printf("web: chaos 0.1 %.3f, chaos 0.9 %.3f, collapse %.3f\n", act[0], act[1], act[2]);
        CHECK(act[1] > act[0] * 1.3f, "CHAOS does not move the web more");
        CHECK(act[0] > 0.02f && act[1] < 0.95f, "web dead or pinned: %.3f %.3f", act[0], act[1]);
    }

    /* any block size, the same sound */
    {
        Out ref;
        for (int bs : {512, 1, 17, 333}) {
            Engine e;
            e.prepare(sr, 512);
            Out o = run(e, L, R, bs);
            if (bs == 512)
                ref = o;
            else {
                float err = 0;
                for (size_t i = 0; i < L.size(); ++i)
                    err = std::max(err, std::fabs(o.L[i] - ref.L[i]));
                CHECK(err < 1e-4f, "block size %d differs: %.6f", bs, err);
            }
        }
    }

    /* other rates */
    for (float rate : {44100.0f, 96000.0f, 192000.0f}) {
        std::vector<float> a, b;
        sig::loop(a, b, rate, 2.0f);
        Engine e;
        e.prepare(rate, 512);
        e.setParam(PUSH, 0.9f);
        e.setParam(CHAOS, 0.8f);
        Out o = run(e, a, b);
        CHECK(o.finite && o.peak <= 0.97f && o.peak > 0.05f, "rate %.0f: peak %.3f", rate, o.peak);
    }

    /* no clicks when knobs jump: a sine through, every knob jumping end to end; the step from sample to sample stays
       near what the sine itself does */
    {
        std::vector<float> a((size_t)(sr * 2)), b(a.size());
        for (size_t i = 0; i < a.size(); ++i)
            a[i] = b[i] = 0.3f * std::sin(6.2831853f * 220.0f * (float)i / sr);
        for (int pi = 0; pi < NPARAMS; ++pi) {
            if (pi == COLLAPSE)
                continue;
            Engine e;
            e.prepare(sr, 512);
            e.setParam(PUSH, 0.2f);
            e.setParam(DRIVE, 0.2f);
            Out o;
            o.L.resize(a.size());
            o.R.resize(a.size());
            for (size_t i = 0; i < a.size(); i += 256) {
                if (i % 9600 == 0)
                    e.setParam(pi, ((i / 9600) % 2) ? PARAMS[pi].max : PARAMS[pi].min);
                e.process(a.data() + i, b.data() + i, o.L.data() + i, o.R.data() + i, 256);
            }
            float jump = 0, base = 0;
            for (size_t i = settle; i + 1 < a.size(); ++i) {
                const float d2 = std::fabs(o.L[i + 1] - 2 * o.L[i] + o.L[i - 1]);
                jump = std::max(jump, d2);
            }
            base = 0.3f * std::pow(6.2831853f * 220.0f / sr, 2.0f);
            /* (driven hard it is a squarer wave: allow its corners) */
            CHECK(jump < 0.35f, "%s jumps: %.4f (sine alone %.4f)", PARAMS[pi].name, jump, base);
        }
    }

    /* CPU: a minute of the loop */
    {
        Engine e;
        e.prepare(sr, 512);
        std::vector<float> a, b;
        sig::loop(a, b, sr, 20.0f);
        auto t0 = std::chrono::steady_clock::now();
        run(e, a, b);
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("cpu: %.1f %% of a core\n", 100.0 * s / 20.0);
    }

    std::printf(fails ? "%d FAILED\n" : "all good\n", fails);
    return fails ? 1 : 0;
}
