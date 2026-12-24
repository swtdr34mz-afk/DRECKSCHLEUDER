/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* The editor: a big stereo pedal. At the top the name and the display (the web of masses and the stereo field,
 * live) with its PROGRAM encoder; five sections in the signal's order - TAPE, DRIVE, PUSH (the big knob), THE WEB,
 * OUTPUT; below them the footswitches ON and COLLAPSE and the level meters. SAUNA's materials: the powder coat with the
 * lamp mirrored in it, glossy black seven-lobed knobs, an OLED behind smoked glass, real 3PDT footswitches.
 * Drawn in units (1400 x 900), scaled to the window (drag the corner). */
#pragma once
#include "PluginProcessor.h"
#include "SectionZoom.h"
#include "TipsText.h"
#include "ManualText.h"
#include "ui/SaunaUi.h"
#include "SwtdPicture.h"

class DreckPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1400, H = 900;
    explicit DreckPanel(DreckProcessor &);
    ~DreckPanel() override;
    void paint(juce::Graphics &) override;
    void resized() override;

    DreckProcessor &proc;
    juce::RangedAudioParameter *param(int i) const;
    std::vector<szoom::Section> zoomSections();

    void touch(int param);                   /* a control in hand: its value on the display */
    void programMenu();
    void stepProgram(int d);
    void pollAll();
    int shownParam = -1;
    double shownAt = -10.0;

    struct Live {
        virtual ~Live() = default;
        virtual void poll() = 0;
    };

private:
    void timerCallback() override;
    void build();
    void renderBackground(juce::Graphics &);
    void printStripe(juce::Graphics &, float scale);
    juce::Image bg;
    float bgScale = 0.0f;
    double lastResize = 0.0;
    int knobGen = -1;
    std::vector<std::unique_ptr<juce::Component>> parts;
    std::vector<Live *> live;
    template <class T, class... A> T *add(A &&...a);
    void saveDialog();
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
};

class DreckEditor : public juce::AudioProcessorEditor
{
public:
    explicit DreckEditor(DreckProcessor &);
    void resized() override;
    void setScaleFactor(float newScale) override;
    bool sized = false;

private:
    DreckProcessor &proc;
    juce::SharedResourcePointer<sui::Resources> resources;   // (before the panel: let go after it)
    DreckPanel panel;
    szoom::Driver zoom{*this, panel, (float)DreckPanel::W, (float)DreckPanel::H, juce::Colour(0xffff8a1c), sui::col::print, nullptr};
    swtd::Tips tips{this, "dreckschleuder", kTips};
    swtd::ValueEntry values{this, tips};
    swtd::HelpButton help{"dreckschleuder"};
    swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DreckEditor)
};
