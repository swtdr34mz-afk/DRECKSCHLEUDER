/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* render <out.f32> <type> <push> <drive> <tape> <tone> <freq|0=noise> <amp> <secs> [mass] [in.f32]
   one test signal through the engine (web, spread, age off), left channel as raw float, for tools/audit.py */
#include "dreck.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using namespace drk;
int main(int argc, char **argv)
{
    if (argc < 10) return 1;
    const float SR = 48000.0f;
    Engine e;
    e.prepare(SR, 512);
    e.setParam(TYPE, (float)std::atof(argv[2]));
    e.setParam(PUSH, (float)std::atof(argv[3]));
    e.setParam(DRIVE, (float)std::atof(argv[4]));
    e.setParam(TAPE, (float)std::atof(argv[5]));
    e.setParam(TONE, (float)std::atof(argv[6]));
    e.setParam(MASS, argc > 10 ? (float)std::atof(argv[10]) : 0.0f);
    e.setParam(CHAOS, 0.0f);
    e.setParam(SPREAD, 0.0f);
    e.setParam(AGE, 0.0f);
    e.setParam(MIX, 1.0f);
    e.setParam(LEVEL, 0.0f);
    e.reset();
    const float f = (float)std::atof(argv[7]), a = (float)std::atof(argv[8]);
    const int n = (int)(SR * std::atof(argv[9]));
    std::vector<float> in((size_t)n), o((size_t)n), r((size_t)n);
    std::mt19937 g(1);
    std::normal_distribution<float> nd(0.0f, 1.0f);
    if (argc > 11) {
        FILE *fp = std::fopen(argv[11], "rb");
        size_t k = fp ? std::fread(in.data(), sizeof(float), in.size(), fp) : 0;
        if (fp) std::fclose(fp);
        for (size_t i = 0; i < in.size(); ++i) in[i] = a * (k ? in[i % k] : 0.0f);
    } else
        for (int i = 0; i < n; ++i) in[(size_t)i] = f > 0 ? a * std::sin(6.2831853f * f * (float)i / SR) : a * nd(g);
    for (int i = 0; i < n; i += 512)
        e.process(in.data() + i, in.data() + i, o.data() + i, r.data() + i, std::min(512, n - i));
    FILE *fp = std::fopen(argv[1], "wb");
    std::fwrite(o.data(), sizeof(float), o.size(), fp);
    std::fclose(fp);
    std::printf("%d\n", e.latency());
    return 0;
}
