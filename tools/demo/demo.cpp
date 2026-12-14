/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* Listening: the test loop dry, through every program, and a COLLAPSE moment, as WAVs.
 *   build-tests/demo out/ [input.wav: 16-bit stereo, instead of the loop] */
#include "dreck.h"
#include "testloop.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static void wav(const std::string &path, const std::vector<float> &L, const std::vector<float> &R, int sr)
{
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const unsigned n = (unsigned)L.size(), bytes = n * 4;
    auto u32 = [&](unsigned v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](unsigned short v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((unsigned)sr); u32((unsigned)sr * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(bytes);
    for (unsigned i = 0; i < n; ++i)
        for (float s : {L[i], R[i]}) {
            int v = (int)(s * 32767.0f);
            v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
            u16((unsigned short)(short)v);
        }
    std::fclose(f);
}

static bool readWav(const char *path, std::vector<float> &L, std::vector<float> &R, int &sr)
{
    FILE *f = std::fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    size_t k;
    while ((k = std::fread(buf, 1, sizeof buf, f)) > 0) d.insert(d.end(), buf, buf + k);
    std::fclose(f);
    size_t p = 12;
    int ch = 2, bits = 16;
    while (p + 8 <= d.size()) {
        unsigned len = d[p + 4] | d[p + 5] << 8 | d[p + 6] << 16 | (unsigned)d[p + 7] << 24;
        if (!std::memcmp(&d[p], "fmt ", 4)) {
            ch = d[p + 10];
            sr = (int)(d[p + 12] | d[p + 13] << 8 | d[p + 14] << 16);
            bits = d[p + 22];
        } else if (!std::memcmp(&d[p], "data", 4)) {
            if (bits != 16) return false;
            const size_t frames = len / (size_t)(2 * ch);
            for (size_t i = 0; i < frames && p + 8 + (i + 1) * 2 * ch <= d.size(); ++i) {
                const unsigned char *s = &d[p + 8 + i * 2 * (size_t)ch];
                float a = (short)(s[0] | s[1] << 8) / 32768.0f, b = ch > 1 ? (short)(s[2] | s[3] << 8) / 32768.0f : a;
                L.push_back(a);
                R.push_back(b);
            }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}

int main(int argc, char **argv)
{
    std::string out = argc > 1 ? argv[1] : ".";
    int sr = 48000;
    std::vector<float> L, R;
    if (argc > 2 ? !readWav(argv[2], L, R, sr) : true)
        sig::loop(L, R, (float)sr, 8.0f, true, 0.5f);
    wav(out + "/00-dry.wav", L, R, sr);
    for (int p = 0; p < drk::numPresets(); ++p) {
        drk::Engine e;
        e.prepare(sr, 512);
        float v[drk::NPARAMS];
        drk::presetValues(p, v);
        for (int i = 0; i < drk::NPARAMS; ++i) e.setParam(i, v[i]);
        std::vector<float> a(L.size()), b(L.size());
        for (size_t i = 0; i < L.size(); i += 512) {
            int n = (int)std::min<size_t>(512, L.size() - i);
            /* the last program: COLLAPSE held for the third and fourth second */
            if (p == drk::numPresets() - 1) e.setParam(drk::COLLAPSE, i > (size_t)sr * 4 && i < (size_t)sr * 6 ? 1.0f : 0.0f);
            e.process(L.data() + i, R.data() + i, a.data() + i, b.data() + i, n);
        }
        char name[64];
        std::snprintf(name, sizeof name, "/%02d-%s.wav", p + 1, drk::presetName(p));
        wav(out + name, a, b, sr);
    }
    /* every drive type, from INIT with the drive at 60 % */
    for (int t = 0; t < drk::NTYPES; ++t) {
        drk::Engine e;
        e.prepare(sr, 512);
        float v[drk::NPARAMS];
        drk::presetValues(0, v);
        for (int i = 0; i < drk::NPARAMS; ++i) e.setParam(i, v[i]);
        e.setParam(drk::TYPE, (float)t);
        e.setParam(drk::DRIVE, 0.6f);
        e.setParam(drk::PUSH, 0.6f);
        e.reset();
        std::vector<float> a(L.size()), b(L.size());
        for (size_t i = 0; i < L.size(); i += 512)
            e.process(L.data() + i, R.data() + i, a.data() + i, b.data() + i, (int)std::min<size_t>(512, L.size() - i));
        wav(out + "/type-" + std::to_string(t + 1) + "-" + drk::TYPE_NAMES[t] + ".wav", a, b, sr);
    }
    return 0;
}
