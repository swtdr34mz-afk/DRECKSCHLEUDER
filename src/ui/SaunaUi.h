/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
/* SAUNA's look: a charcoal powder-coated panel between walnut cheeks, sections framed by grey bands, wide white
 * print (Michroma), glossy black seven-lobed knobs over a printed 0-6 dial, square black keys with a red LED, an OLED
 * behind smoked glass, green-yellow-red meter LEDs. One lamp to the left of the synth: its reflection lies in the
 * powder coat's grain and on the knobs' gloss, never over them. Fonts embedded (Michroma, Fira Sans, Anonymous Pro:
 * SIL OFL, fonts/). */
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace sui
{
namespace col
{
const juce::Colour panel{0xff2d2f31}, plate{0xff232526}, band{0xff5f6265}, print{0xffe9e8e3}, printDim{0xffa9a8a3},
    red{0xffff2a1c}, oled{0xffe8f6ff}, oledBg{0xff020304};
}
enum class Face { wide, label, mono };

/* the fonts, the knobs' pictures: alive while an editor is open (a SharedResourcePointer), let go on the message thread */
struct Resources
{
    Resources() = default;
    ~Resources();
};
juce::Font font(Face f, float height);
float textWidth(const juce::Font &, const juce::String &);
/* print: wide letters, spaced */
void print(juce::Graphics &, const juce::String &, juce::Rectangle<float>, float size,
           juce::Justification j = juce::Justification::centred, juce::Colour c = col::print, float tracking = 0.12f);

/* a glossy black seven-lobed knob of diameter d (units) centred at c, turned by 'angle' radians (the whole cap turns),
   seed: this knob's own wear; its pictures come from a background pool (knobGeneration() counts the new ones) */
void paintKnob(juce::Graphics &, juce::Point<float> c, float d, float angle, juce::uint32 seed, bool line = true);
int knobGeneration();
/* the face's powder coat (HOLYMOLY's): the pebbling, the lamp mirrored in it (upper right), at density sc */
void powderCoat(juce::Graphics &, juce::Rectangle<float> r, float sc, juce::Colour base, bool fill = true);
/* its printed dial: the ring of arcs and the numbers 0..6 */
void dial(juce::Graphics &, juce::Point<float> c, float d, bool numbers = true);
/* a square black key with a red LED in its top half (lit 0..1), pressed or not */
void key(juce::Graphics &, juce::Rectangle<float> r, float lit, bool down, juce::uint32 seed, juce::Colour led = col::red);
void ledDot(juce::Graphics &, juce::Point<float> c, float r, float lit, juce::Colour on);
void oledGlass(juce::Graphics &, juce::Rectangle<float> r);
} // namespace sui
