/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* DRECKSCHLEUDER: a stereo overdrive pedal with a tape machine in front and a web of masses that moves it.
 *
 *   in -> TAPE (first of all: pre-/de-emphasis round a saturation with a memory, head bump, warmth, wow and flutter)
 *      -> DRIVE, five types (TYPE)                                                                         [2x rate]
 *           SCREAM  the modern screamer: the bass goes round it, the rest gets the mid hump and a soft clip, blended in
 *           OD      the first compact overdrive: the bass cut, the mids focused, three diodes in the feedback (asymmetric)
 *           BLUES   the blues breaker: two gain stages that lean on each other, four diodes (symmetric, soft)
 *           GOLD    the centaur: a clean and a dirty path, the gain mixes them; germanium, very soft; more gain, more headroom
 *           RODENT  all-out terror: lots of gain, hard symmetric diodes; TONE is its FILTER
 *         turned up, every type focuses (a resonant peak round 1 kHz, the dynamics evened out); TONE after it
 *      -> SPREAD (placed by frequency: the bass in the middle, the low mids a little out, the mids halfway, the
 *                 highs all the way out; further with the drive)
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
enum Kind { C, S, K };
constexpr int NTYPES = 5;
extern const char *const TYPE_NAMES[NTYPES];   /* SCREAM, OD, BLUES, GOLD, RODENT */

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
constexpr int NBANDS = 3;   /* the bands spread out (above the mono bass): low mids, mids, highs */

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
    float bandWidth(int k) const;     /* how far out a band is now: 0 (middle) .. 1 (all the way out) */
    float drive() const;              /* the drive as it is now (PUSH, DRIVE, MASS, COLLAPSE): 0..1 */
    float width() const;              /* how far it is spread now: 0..1 */
    float inLevel() const, outLevel() const;   /* peaks, linear */

    struct Impl;

  private:
    std::unique_ptr<Impl> d;
};
}
