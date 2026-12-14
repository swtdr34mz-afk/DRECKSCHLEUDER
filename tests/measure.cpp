/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* Measurements for A/B (no JUCE): aliasing, the sub's cleanliness, level against drive.
 *   build-tests/measure */
#include "dreck.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>
using namespace drk;
static const float SR = 48000.0f;

static std::vector<float> runSine(int type, float push, float freq, float amp, std::vector<float> &out)
{
    Engine e;
    e.prepare(SR, 512);
    e.setParam(TYPE, (float)type);
    e.setParam(PUSH, push);
    e.setParam(DRIVE, push);
    e.setParam(CHAOS, 0.0f);
    e.setParam(SPREAD, 0.0f);
    e.setParam(AGE, 0.0f);
    if (const char *t = std::getenv("TAPE")) e.setParam(TAPE, (float)std::atof(t));
    if (const char *t = std::getenv("PUSHV")) { e.setParam(PUSH, (float)std::atof(t)); e.setParam(DRIVE, (float)std::atof(t)); }
    e.reset();
    const int n = (int)SR * 2;
    std::vector<float> in((size_t)n), r((size_t)n);
    out.assign((size_t)n, 0.0f);
    for (int i = 0; i < n; ++i)
        in[(size_t)i] = amp * std::sin(6.2831853f * freq * (float)i / SR);
    for (int i = 0; i < n; i += 512)
        e.process(in.data() + i, in.data() + i, out.data() + i, r.data() + i, std::min(512, n - i));
    return in;
}

int main(int argc, char **argv)
{
    /* raw float files for tools/analyse.py: alias-<type>.f32 (5.3 kHz, full drive), sub-<type>.f32 (50 Hz, full drive) */
    const std::string dir = argc > 1 ? argv[1] : "/tmp/meas";
    for (int t = 0; t < NTYPES; ++t)
        for (int k = 0; k < 2; ++k) {
            std::vector<float> o;
            runSine(t, 1.0f, k ? 50.0f : 5300.0f, 0.5f, o);
            FILE *fp = std::fopen((dir + (k ? "/sub-" : "/alias-") + TYPE_NAMES[t] + ".f32").c_str(), "wb");
            if (fp) {
                std::fwrite(o.data(), sizeof(float), o.size(), fp);
                std::fclose(fp);
            }
        }
    return 0;
}
