/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
#include "PluginProcessor.h"
#include "SwtdFolder.h"
#include "SwtdPresets.h"

using namespace drk;

juce::AudioProcessorValueTreeState::ParameterLayout DreckProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < NPARAMS; i++) {
        const ParamDef &d = PARAMS[i];
        juce::ParameterID pid{d.id, 1};
        if (d.kind == K) {
            juce::StringArray names;
            for (auto *n : TYPE_NAMES)
                names.add(n);
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid, d.name, names, (int)d.def));
        } else if (d.kind == S)
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid, d.name, juce::StringArray{"OFF", "ON"}, d.def >= 0.5f ? 1 : 0));
        else
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                pid, d.name, juce::NormalisableRange<float>(d.min, d.max), d.def,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction([i](float v, int) {
                    char t[32];
                    paramText(i, v, t, sizeof t);
                    return juce::String(t);
                })));
    }
    return layout;
}

DreckProcessor::DreckProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "DRECKSCHLEUDER", createLayout())
{
    for (int i = 0; i < NPARAMS; i++)
        raw.push_back(apvts.getRawParameterValue(paramId(i)));
    loadUserPresets();
    setCurrentProgram(1);   /* (BANDSALAT, the first SIGNATURE sound, when the plugin opens) */
    setupRemote();
}

/* the phone remote: the main controls, the footswitches and the presets */
void DreckProcessor::setupRemote()
{
    using K = swtd::remote::Kind;
    for (auto [id, label, group] : {std::tuple{"push", "Push", "DRECK"}, {"tape", "Tape", "TAPE"}, {"age", "Age", "TAPE"},
                                    {"drive", "Drive", "DRIVE"}, {"tone", "Tone", "DRIVE"}, {"mass", "Mass", "WEB"},
                                    {"chaos", "Chaos", "WEB"}, {"spread", "Spread", "OUTPUT"}, {"mix", "Mix", "OUTPUT"},
                                    {"level", "Level", "OUTPUT"}})
        remote.addParam(id, label, group, K::knob);
    remote.setPresetHooks([this](int d) {
                              const int n = programCount();
                              if (n > 0)
                                  setCurrentProgram((juce::jlimit(0, n - 1, program) + d + n) % n);
                          },
                          [this] { return getProgramName(program); });
    remote.start();
}

/* ----------------------------------------------------------------------------------- programs --- */
juce::File DreckProcessor::presetFolder() { return swtd::folder::of("DRECKSCHLEUDER").getChildFile("Presets"); }

void DreckProcessor::loadUserPresets()
{
    userPresets.clear();
    userCategories.clear();
    for (auto &f : swtd::presets::files(presetFolder(), "*.dreck"))
        if (auto xml = juce::XmlDocument::parse(f)) {
            if (!xml->hasTagName("DRECKPRESET"))
                continue;
            UserPreset u;
            u.name = xml->getStringAttribute("name", f.getFileNameWithoutExtension());
            u.v.resize(NPARAMS);
            for (int i = 0; i < NPARAMS; i++)
                u.v[(size_t)i] = juce::jlimit(PARAMS[i].min, PARAMS[i].max, (float)xml->getDoubleAttribute(PARAMS[i].id, PARAMS[i].def));
            userPresets.push_back(std::move(u));
            userCategories.push_back(swtd::presets::categoryOf(f, presetFolder()));
        }
}

int DreckProcessor::writePreset(const juce::String &name)
{
    auto clean = name.trim().toUpperCase().substring(0, 18);
    if (clean.isEmpty())
        return -1;
    juce::XmlElement xml("DRECKPRESET");
    xml.setAttribute("name", clean);
    xml.setAttribute("version", 1);
    for (int i = 0; i < NPARAMS; i++)
        if (i != ON && i != COLLAPSE)   /* (the footswitches are not part of a sound) */
            xml.setAttribute(PARAMS[i].id, raw[(size_t)i]->load());
    auto folder = presetFolder();
    folder.createDirectory();
    if (!xml.writeTo(folder.getChildFile(juce::File::createLegalFileName(clean) + ".dreck")))
        return -1;
    loadUserPresets();
    for (size_t i = 0; i < userPresets.size(); i++)
        if (userPresets[i].name == clean) {
            program = numPresets() + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            return program;
        }
    return -1;
}

void DreckProcessor::setCurrentProgram(int index)
{
    std::vector<float> v((size_t)NPARAMS);
    if (index >= 0 && index < numPresets())
        presetValues(index, v.data());
    else if (index >= numPresets() && index < programCount())
        v = userPresets[(size_t)(index - numPresets())].v;
    else
        return;
    program = index;
    for (int i = 0; i < NPARAMS; i++) {
        if (i == ON || i == COLLAPSE)   /* (a program change leaves the footswitches where they are) */
            continue;
        if (auto *p = apvts.getParameter(paramId(i)))
            p->setValueNotifyingHost(p->convertTo0to1(v[(size_t)i]));
    }
}

const juce::String DreckProcessor::getProgramName(int index)
{
    if (index >= 0 && index < numPresets())
        return presetName(index);
    if (index >= numPresets() && index < programCount())
        return userPresets[(size_t)(index - numPresets())].name;
    return {};
}

/* -------------------------------------------------------------------------------------- audio --- */
bool DreckProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    const auto out = layouts.getMainOutputChannelSet(), in = layouts.getMainInputChannelSet();
    return out == juce::AudioChannelSet::stereo() && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void DreckProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    engine.prepare(sampleRate, juce::jmax(16, samplesPerBlock));
    setLatencySamples(engine.latency());
    fresh = true;
}

void DreckProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int ins = getTotalNumInputChannels();
    for (const auto meta : midi)
        midiLearn.handle(meta.getMessage(), *this, false);
    midi.clear();
    for (int i = 0; i < NPARAMS; i++) {
        const float v = raw[(size_t)i]->load();
        if (fresh || v != sent[i]) {
            engine.setParam(i, v);
            sent[i] = v;
        }
    }
    fresh = false;
    if (buffer.getNumChannels() < 2)
        return;
    float *L = buffer.getWritePointer(0), *R = buffer.getWritePointer(1);
    if (ins < 2)   /* (a mono input: the same on both sides) */
        buffer.copyFrom(1, 0, buffer, 0, 0, n);
    for (int c = 2; c < buffer.getNumChannels(); c++)
        buffer.clear(c, 0, n);
    engine.process(L, R, L, R, n);
    meterIn = engine.inLevel();
    meterOut = engine.outLevel();
    driveNow = engine.drive();
    widthNow = engine.width();
    for (int i = 0; i < NMASS; i++)
        mass[(size_t)i] = engine.massPos(i);
    for (int k = 0; k < NBANDS; k++)
        pans[(size_t)k] = engine.bandWidth(k);
}

/* -------------------------------------------------------------------------------------- state --- */
void DreckProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    state.setProperty("program", program, nullptr);
    state.setProperty("programName", getProgramName(program), nullptr);
    state.setProperty("uiScale", uiScale.load(), nullptr);
    state.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    midiLearn.save(state, *this);
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void DreckProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            auto state = juce::ValueTree::fromXml(*xml);
            program = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("program", 0));
            if (state.hasProperty("programName")) {
                const auto want = state.getProperty("programName").toString();
                if (getProgramName(program) != want)
                    for (int i = 0; i < programCount(); i++)
                        if (getProgramName(i) == want) {
                            program = i;
                            break;
                        }
            }
            state.removeProperty("programName", nullptr);
            program = juce::jlimit(0, juce::jmax(0, programCount() - 1), program);
            uiScale = juce::jlimit(0.3f, 2.0f, (float)state.getProperty("uiScale", 0.8f));
            uiScaleSet = (bool)state.getProperty("uiScaleSet", false);
            midiLearn.load(state, *this);
            apvts.replaceState(state);
        }
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new DreckProcessor(); }
