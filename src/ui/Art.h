/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (MF FRANZBAER; DROHNE) */
/* The panel's materials, each a surface lit pixel by pixel by one desk lamp (above the panel's top left, a little in
 * front of it) and seen from the player's eye: the face of ground aluminium (its grinding lines, the lamp's reflection
 * drawn out across them as ground metal does it, fingerprints in it, polished where hands go, dust), the EDIT strip's
 * charcoal powder coat, the oiled oak cheeks with their varnish catching the lamp only here and there, the knobs (black
 * plastic: a ribbed side, a fillet, a satin top - each one its own), the buttons' caps, the faders' caps. Drawn once,
 * kept as images at 2 or 3 pixels a unit. */
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <vector>

namespace fb_art {

struct Light { float lx, ly, lz, vx, vy, vz; };    /* the lamp and the eye, in panel units (z: above the panel) */
extern const Light LAMP;
struct Print { juce::Point<float> at; float size, angle; juce::uint32 seed; };   /* a fingerprint */

/* ground aluminium (base: its colour), polished near the wear areas, fingerprints, dust; the panel's origin offset
   (ox, oy) places it under the lamp */
juce::Image groundMetal(int w, int h, float scale, juce::Colour base, juce::uint32 seed, float ox, float oy,
                        const std::vector<juce::Rectangle<float>> &wear, const std::vector<Print> &prints);
juce::Image powderCoat(int w, int h, float scale, juce::Colour base, juce::uint32 seed, float ox, float oy,
                       const std::vector<Print> &prints);
juce::Image woodCheek(int w, int h, float scale, bool right, float ox);
void scratches(juce::Graphics &g, juce::Rectangle<float> a, juce::uint32 seed, juce::Colour light, juce::Colour dark);

/* a knob: its body (lit, without the pointer) and its gloss (the lamp's reflection, drawn over the pointer) */
struct KnobImages { juce::Image body, gloss; float size; };
KnobImages knob(float d, juce::Point<float> at, juce::uint32 variant, float scale);
juce::Image buttonCap(float d, juce::Point<float> at, juce::uint32 variant, float scale);   /* (d + 20) square */
juce::Image faderCap(juce::Point<float> at, juce::uint32 variant, float scale);             /* 44 x 34 */

void led(juce::Graphics &g, juce::Point<float> c, float r, float on, juce::Colour col);       /* with its bezel */
void jack(juce::Graphics &g, juce::Point<float> c, float r, juce::uint32 v);
void screw(juce::Graphics &g, juce::Point<float> c, float r, juce::uint32 seed, bool black);
void rearStrip(juce::Graphics &g, juce::Rectangle<float> r);
void rearJack(juce::Graphics &g, juce::Point<float> c, float r, juce::uint32 v);
void rearSwitch(juce::Graphics &g, juce::Point<float> c);
void rearMidi(juce::Graphics &g, juce::Point<float> c, float r);
void releaseCaches();

} // namespace fb_art
