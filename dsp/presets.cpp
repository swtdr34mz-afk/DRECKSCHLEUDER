/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* The factory programs: Init and three SIGNATURE sounds to learn from - the rest is yours. */
#include "dreck.h"

namespace drk
{
namespace
{
struct Preset {
    const char *name;
    float v[NPARAMS];
};
/*                     PUSH  TAPE  AGE   DRIVE TONE  MASS  CHAOS SPREAD MIX  LEVEL ON  COLLAPSE TYPE */
const Preset PRESETS[] = {
    {"INIT",          {0.35f, 0.5f, 0.2f, 0.5f, 0.5f, 0.5f, 0.3f, 0.6f, 1.0f, 0.0f, 1, 0, 0}},
    /* tape first: a soft, wobbly machine that glues a drum bus or a synth line, the drive barely touched */
    {"BANDSALAT",     {0.25f, 0.85f, 0.6f, 0.22f, 0.42f, 0.45f, 0.35f, 0.45f, 1.0f, 0.0f, 1, 0, 2}},
    /* heavy, slow, thick: basslines and kicks smeared into one fat block, the low end kept in the middle */
    {"SCHLAMM",       {0.55f, 0.85f, 0.15f, 0.45f, 0.4f, 0.95f, 0.22f, 0.35f, 1.0f, 0.0f, 1, 0, 3}},
    /* light masses, a wild web: every hit throws the dirt somewhere else in the stereo field */
    {"ZENTRIFUGE",    {0.75f, 0.4f, 0.3f, 0.65f, 0.6f, 0.25f, 0.82f, 1.0f, 0.85f, 0.0f, 1, 0, 4}},
};
constexpr int N = (int)(sizeof PRESETS / sizeof PRESETS[0]);
}

int numPresets() { return N; }
const char *presetName(int i) { return i >= 0 && i < N ? PRESETS[i].name : ""; }
void presetValues(int i, float *v)
{
    for (int k = 0; k < NPARAMS; ++k)
        v[k] = i >= 0 && i < N ? PRESETS[i].v[k] : PARAMS[k].def;
}
}
