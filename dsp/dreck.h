/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* DRECKSCHLEUDER: a stereo overdrive pedal with a tape machine in front and a web of masses that moves it.
 *
 *   in -> TAPE (saturation with a little memory, head bump, wow and flutter, the highs lost with AGE)
 *      -> DRIVE (tight low end, a mid hump, an asymmetric clipper; TONE after it)          [both at 2x the rate]
 *      -> SPREAD (the bass below 150 Hz stays mono; the overtones are thrown out to the sides, and past
 *                 about 60 % drive the bands themselves fly apart, placed by the web)
 *      -> automatic level match -> MIX -> LEVEL -> hearing protection -> out
 *
 *   THE WEB   five masses on springs (as in COLLAPSE): every hit in the input pushes them. MASS: their weight
 *             (light: nervous jumps, heavy: slow swings, deeper and dirtier). CHAOS: how they are tied (chain, ring,
 *             star, mesh) and how hard a hit pushes. They move the drive, the clipper's bias, the tape's wow and
 *             where the bands sit in the stereo field.
 *   PUSH      one knob for all of it: more drive, more chaos, more spread, on a curve.
 *   COLLAPSE  the momentary footswitch: held, the web goes wild and the drive jumps; let go, it settles.
 *
 * No JUCE in here. All calls from the audio thread except prepare(). In place is fine (in == out). */
#pragma once
#include <cstdint>
#include <memory>

namespace drk
{
enum Kind { C, S };

#define P(e, id, name, mn, mx, def, kind) e,
enum ParamId {
#include "params.inc"
    NPARAMS
};
#undef P

struct ParamDef {
    const char *id, *name;
    float min, max, def;
    int kind;
};
extern const ParamDef PARAMS[NPARAMS];
int paramIndex(const char *id);
void paramText(int i, float v, char *out, int n);

constexpr int NMASS = 5;
constexpr int NBANDS = 3;   /* the bands that fly apart (above the mono bass) */

/* the presets: Init and the SIGNATURE sounds */
int numPresets();
const char *presetName(int i);
void presetValues(int i, float *v);   /* fills all NPARAMS */

class Engine
{
  public:
    Engine();
    ~Engine();
    void prepare(double sampleRate, int maxBlock);
    void reset();
    void setParam(int i, float v);    /* in the parameter's own units */
    float param(int i) const;

    void process(const float *inL, const float *inR, float *outL, float *outR, int n);
    int latency() const;              /* samples: the oversampling and the limiter's look-ahead */
    bool sleeping() const;            /* silence in, silence out: nothing computed */

    /* for the panel */
    float massPos(int i) const;       /* -1..1 */
    float bandPan(int k) const;       /* -1 (left) .. 1 (right) */
    float drive() const;              /* the drive as it is now (PUSH, DRIVE, MASS, COLLAPSE): 0..1 */
    float width() const;              /* how far it is spread now: 0..1 */
    float inLevel() const, outLevel() const;   /* peaks, linear */

    struct Impl;

  private:
    std::unique_ptr<Impl> d;
};
}
