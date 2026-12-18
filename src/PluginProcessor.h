/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* DRECKSCHLEUDER as a plugin (VST3, AU on the Mac, LV2 on Linux) and a standalone app: the engine (dsp/dreck.h), all
 * its parameters for the host, the programs (Init and the SIGNATURE sounds, then your own: files in
 * Documents/DRECKSCHLEUDER/Presets), MIDI in for MIDI Learn (the footswitches on a controller's pads). */
#pragma once
#include <memory>
#include <array>
#include <atomic>
#include <juce_audio_utils/juce_audio_utils.h>
#include "dreck.h"
#include "SwtdMidiLearn.h"
#include "SwtdRemote.h"

class DreckProcessor : public juce::AudioProcessor, public swtd::MidiLearnHost
{
public:
    std::shared_ptr<void> uiKeep;   /* (the editor's drawn parts, see createEditor) */
private:
public:
    swtd::MidiLearn midiLearn;                   /* the plugin's own MIDI learn (saved with the project) */
    swtd::MidiLearn &getMidiLearn() override { return midiLearn; }
    DreckProcessor();
    ~DreckProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "DRECKSCHLEUDER"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    static constexpr int HOST_PROGRAMS = 1024;
    int getNumPrograms() override { return wrapperType == wrapperType_VST3 ? juce::jmax(HOST_PROGRAMS, programCount()) : programCount(); }
    int programCount() const { return drk::numPresets() + (int)userPresets.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    struct UserPreset {
        juce::String name;
        std::vector<float> v;
    };
    std::vector<UserPreset> userPresets;
    std::vector<juce::String> userCategories;
    static juce::File presetFolder();
    void loadUserPresets();
    int writePreset(const juce::String &name);

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String paramId(int i) { return drk::PARAMS[i].id; }

    /* for the panel (written by the audio thread, read by the display) */
    std::atomic<float> meterIn{0.0f}, meterOut{0.0f}, driveNow{0.0f}, widthNow{0.0f};
    std::array<std::atomic<float>, drk::NMASS> mass{};
    std::array<std::atomic<float>, drk::NBANDS> pans{};   /* (each band's width, 0..1) */
    std::atomic<float> uiScale{0.8f};
    std::atomic<bool> uiScaleSet{false};

    swtd::remote::Remote remote{"DRECKSCHLEUDER", juce::Colour(0xffff8a1c), this};

private:
    drk::Engine engine;
    std::vector<std::atomic<float> *> raw;
    float sent[drk::NPARAMS] = {};
    bool fresh = true;
    int program = 0;
    void setupRemote();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DreckProcessor)
};
