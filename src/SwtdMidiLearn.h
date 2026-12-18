/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz
 *
 * SwtdMidiLearn.h - the plugin's own MIDI learn, for every host (Ableton, the Standalone ...).
 *
 * A right click on a control: "MIDI Learn" / "Forget MIDI (CC n)" from the plugin, then the host's own menu below
 * (where the host offers one). After "MIDI Learn" the next CC that comes in is that control's. The assignments are
 * saved with the project. A learned CC comes first: the plugin's fixed CCs (mod wheel, ...) skip it.
 *
 * Wiring (header only, JUCE):
 *   processor: public swtd::MidiLearnHost, a member  swtd::MidiLearn midiLearn;
 *              swtd::MidiLearn &getMidiLearn() override { return midiLearn; }
 *   MIDI:      if (midiLearn.handle(msg, *this, mpeMember)) continue;   (before the plugin's own CC handling;
 *              mpeMember: MPE on and the message on a member channel 2..16 - those CCs stay the note's)
 *   state:     midiLearn.save(state, *this) in getStateInformation, midiLearn.load(state, *this) in setStateInformation
 *              (state: the ValueTree that is written / read)
 *   editor:    the right click calls swtd::MidiLearn::showMenu(component, mouseEvent, param) instead of the host's menu
 *              (showMenuFor(component, param) where the right click was already seen).
 */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "SwtdGesture.h"
#include <array>
#include <atomic>

namespace swtd
{
class MidiLearn;

/* the processor offers its MidiLearn to the editor (found by a cast, so any plugin's editor can use it) */
struct MidiLearnHost
{
    virtual ~MidiLearnHost() = default;
    virtual MidiLearn &getMidiLearn() = 0;
};

class MidiLearn : private juce::Timer
{
public:
    static constexpr int NONE = -1;
    static constexpr int ITEM_LEARN = 0x5D1001, ITEM_FORGET = 0x5D1002;   /* (clear of the host's item IDs) */
    MidiLearn()
    {
        for (auto &a : map)
            a.store(NONE);
        for (auto &v : pending)
            v.store(-1.0f);
    }
    ~MidiLearn() override { stopTimer(); }

    /* ---- the audio thread ---- */
    /* true: the message was a learned (or just learned) CC and is used up */
    bool handle(const juce::MidiMessage &m, juce::AudioProcessor &proc, bool mpeMember = false)
    {
        if (!m.isController() || mpeMember)
            return false;
        const int cc = m.getControllerNumber();
        if (!learnable(cc))
            return false;
        const int want = learning.load();
        if (want != NONE) {
            for (auto &a : map)                          /* one CC per control, one control per CC */
                if (a.load() == want)
                    a.store(NONE);
            map[(size_t)cc].store(want);
            learning.store(NONE);
            changed.store(true);
        }
        const int idx = map[(size_t)cc].load();
        if (idx == NONE)
            return false;
        /* no host call from the audio thread: the value waits here, the message thread hands it on (with a gesture) */
        owner.store(&proc);
        pending[(size_t)cc].store((float)m.getControllerValue() / 127.0f);
        return true;
    }

    /* ---- the message thread ---- */
    void learn(int paramIndex)
    {
        learning.store(paramIndex);
        startTimerHz(30);
    }
    void cancel() { learning.store(NONE); }
    bool isLearning(int paramIndex) const { return paramIndex != NONE && learning.load() == paramIndex; }
    void forget(int paramIndex)
    {
        for (auto &a : map)
            if (a.load() == paramIndex)
                a.store(NONE);
        if (learning.load() == paramIndex)
            learning.store(NONE);
    }
    int ccFor(int paramIndex) const
    {
        for (int c = 0; c < 128; c++)
            if (map[(size_t)c].load() == paramIndex)
                return c;
        return NONE;
    }
    /* true once after a CC was learned (an editor may show it) */
    bool justLearned() { return changed.exchange(false); }

    /* saved by the parameter's ID, so a new parameter order keeps the assignments */
    void save(juce::ValueTree &state, const juce::AudioProcessor &proc) const
    {
        juce::ValueTree t("SWTDMIDILEARN");
        auto &params = proc.getParameters();
        for (int c = 0; c < 128; c++) {
            const int idx = map[(size_t)c].load();
            if (idx != NONE && idx < params.size())
                if (auto *p = dynamic_cast<juce::AudioProcessorParameterWithID *>(params[idx])) {
                    juce::ValueTree a("CC");
                    a.setProperty("cc", c, nullptr);
                    a.setProperty("id", p->paramID, nullptr);
                    t.appendChild(a, nullptr);
                }
        }
        auto old = state.getChildWithName("SWTDMIDILEARN");
        if (old.isValid())
            state.removeChild(old, nullptr);
        state.appendChild(t, nullptr);
    }
    /* takes the assignments out of the state (so the APVTS never sees them); none saved: none learned */
    void load(juce::ValueTree &state, const juce::AudioProcessor &proc)
    {
        for (auto &a : map)
            a.store(NONE);
        learning.store(NONE);
        auto t = state.getChildWithName("SWTDMIDILEARN");
        if (!t.isValid())
            return;
        auto &params = proc.getParameters();
        for (auto a : t) {
            const int c = (int)a.getProperty("cc", -1);
            const juce::String id = a.getProperty("id").toString();
            if (c < 0 || c > 127 || id.isEmpty())
                continue;
            for (int i = 0; i < params.size(); i++)
                if (auto *p = dynamic_cast<juce::AudioProcessorParameterWithID *>(params[i]))
                    if (p->paramID == id) {
                        map[(size_t)c].store(i);
                        break;
                    }
        }
        state.removeChild(t, nullptr);
        for (auto &a : map)
            if (a.load() != NONE) {
                startTimerHz(30);
                break;
            }
    }

    /* a right click on a control: the plugin's two items, then the host's menu (MIDI learn, automation ...) where
       there is one. True: it was a right click (the control does nothing else with it). */
    static bool showMenu(juce::Component &c, const juce::MouseEvent &e, juce::AudioProcessorParameter *p)
    {
        if (!e.mods.isPopupMenu())
            return false;
        showMenuFor(c, p);
        return true;
    }

    /* the same menu, for a plugin that has already seen the right click (no mouse event at hand) */
    static void showMenuFor(juce::Component &c, juce::AudioProcessorParameter *p)
    {
        if (p == nullptr)
            return;
        auto *ed = dynamic_cast<juce::AudioProcessorEditor *>(&c);
        if (ed == nullptr)
            ed = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
        if (ed == nullptr)
            return;
        auto *host = dynamic_cast<MidiLearnHost *>(ed->getAudioProcessor());
        std::unique_ptr<juce::HostProvidedContextMenu> hostMenu;
        if (auto *ctx = ed->getHostContext())
            hostMenu = ctx->getContextMenuForParameter(p);
        if (host == nullptr) {                           /* (a plugin not wired yet: the host's menu as before) */
            if (hostMenu)
                hostMenu->showNativeMenu(ed->getMouseXYRelative());
            return;
        }
        MidiLearn &ml = host->getMidiLearn();
        const int idx = p->getParameterIndex();
        const int cc = ml.ccFor(idx);
        juce::PopupMenu m;
        if (ml.isLearning(idx))
            m.addItem(ITEM_LEARN, "MIDI Learn: move a controller ... (click to cancel)");
        else
            m.addItem(ITEM_LEARN, "MIDI Learn");
        m.addItem(ITEM_FORGET, cc == NONE ? juce::String("Forget MIDI") : "Forget MIDI (CC " + juce::String(cc) + ")", cc != NONE);
        if (hostMenu) {
            m.addSeparator();
            m.addSectionHeader("Host");
            auto hm = hostMenu->getEquivalentPopupMenu();
            for (juce::PopupMenu::MenuItemIterator it(hm); it.next();)
                m.addItem(it.getItem());
        }
        juce::Component::SafePointer<juce::AudioProcessorEditor> safe(ed);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&c).withMousePosition(),
                        [safe, &ml, idx](int r) {
                            if (safe == nullptr)
                                return;
                            if (r == ITEM_LEARN) {
                                if (ml.isLearning(idx)) ml.cancel();
                                else ml.learn(idx);
                            } else if (r == ITEM_FORGET)
                                ml.forget(idx);
                        });
    }

private:
    /* bank select, data entry, (N)RPN and the channel mode messages stay the host's / the plugin's */
    static bool learnable(int cc)
    {
        return !(cc == 0 || cc == 32 || cc == 6 || cc == 38 || (cc >= 96 && cc <= 101) || cc >= 120);
    }
    std::array<std::atomic<int>, 128> map;
    /* the message thread: hand waiting CC values to the host, a gesture around each run of moves */
    void timerCallback() override
    {
        auto *proc = owner.load();
        if (proc == nullptr)
            return;
        auto &params = proc->getParameters();
        for (int c = 0; c < 128; c++) {
            const float v = pending[(size_t)c].exchange(-1.0f);
            const int idx = map[(size_t)c].load();
            auto *p = (idx != NONE && idx < params.size()) ? params[idx] : nullptr;
            auto *open = (quiet[(size_t)c] >= 0 && openIdx[(size_t)c] < params.size()) ? params[openIdx[(size_t)c]] : nullptr;
            if (quiet[(size_t)c] >= 0 && open != p) {          /* the CC was re-learnt / forgotten mid-move: close the old one */
                if (open != nullptr)
                    swtd::gestureEnd(open);
                quiet[(size_t)c] = -1;
            }
            if (v >= 0.0f && p != nullptr) {
                if (quiet[(size_t)c] < 0) {
                    swtd::gestureBegin(p);
                    openIdx[(size_t)c] = idx;
                }
                quiet[(size_t)c] = 0;
                if (std::abs(p->getValue() - v) > 1.0e-4f)
                    p->setValueNotifyingHost(v);
            } else if (quiet[(size_t)c] >= 0 && ++quiet[(size_t)c] > 9) {   /* ~0.3 s still: the move is over */
                if (p != nullptr)
                    swtd::gestureEnd(p);
                quiet[(size_t)c] = -1;
            }
        }
    }
    std::array<std::atomic<float>, 128> pending;   /* -1: nothing waiting */
    std::array<int, 128> quiet = makeQuiet();
    std::array<int, 128> openIdx{};                /* message thread: the parameter its open gesture belongs to */      /* message thread: -1 no gesture open, else ticks without a move */
    std::atomic<juce::AudioProcessor *> owner{nullptr};
    static std::array<int, 128> makeQuiet()
    {
        std::array<int, 128> q;
        q.fill(-1);
        return q;
    }

    std::atomic<int> learning{NONE};
    std::atomic<bool> changed{false};
};
} // namespace swtd
