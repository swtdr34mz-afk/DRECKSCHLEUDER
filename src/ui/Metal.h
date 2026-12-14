/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SCHALL&RAUM; DRECKSCHLEUDER) */
/* The metal parts, traced: the toggle switches (40 x 54 units, the switch at the centre; position 0 the lever up) and
 * the patch jacks (32 x 32 units, the jack at the centre, a unit higher). under: the panel's colour (in the chrome). */
#pragma once
#include <juce_graphics/juce_graphics.h>
#include <functional>

namespace sr_metal {
juce::Image toggle(int position, int positions, int variant, juce::Colour under, float sc);
juce::Image jack(int variant, juce::Colour under, float sc);
/* the pedal's footswitch (88 x 106 units; the panel point under its axis 40 units from the left, 60 from the top) */
juce::Image footswitch(bool down, int variant, juce::Colour under, float sc);
/* a machined, black anodized knob of radius R (its picture: 2R+34 wide, 2R+0.31R+26 high; the axis R+14 from the
   left, R+0.31R+6 from the top); wear 0 .. 1 */
juce::Image knob(float R, int variant, float wear, juce::Colour under, float sc);
void release();
}
