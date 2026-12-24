/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
#include "PluginEditor.h"
#include "SwtdGesture.h"
#include "SwtdMidiLearn.h"
#include "SwtdPresets.h"
#include "WindowMath.h"
#include "WindowSize.h"
#include "ui/Art.h"
#include "ui/Metal.h"
#include "BinaryData.h"
#include <map>
#include "SwtdPicture.h"

using namespace drk;
using Panel = DreckPanel;

namespace
{
constexpr float PI = 3.14159265f;
constexpr double SHOW_FOR = 1.6;
/* the pedal's own colours: a dark, muddy olive powder coat, amber light */
const juce::Colour FACE{0xff2a2822}, PLATE{0xff201e1a}, BAND{0xff514b3e}, AMBER{0xffff8a1c}, OLED{0xffffb44a};
constexpr float KD = 92.0f, KD_BIG = 150.0f, KD_OUT = 78.0f, KD_DRV = 82.0f;   /* the knobs' diameters */
const juce::Point<float> TYPE_AT(430, 548);   /* the drive's type switch */
constexpr float TYPE_R = 62.0f, TYPE_D = 62.0f;
inline float typeAngle(int t) { return (-80.0f + 40.0f * (float)t) * 3.14159265f / 180.0f; }   /* (from straight up) */

/* the box: its die-cast edge and the face inside */
const juce::Rectangle<float> ENC(18, 14, 1364, 872), FACEAREA(32, 28, 1336, 844);
/* the sections: their area and title */
struct Sec { const char *title; float x0, y0, x1, y1; };
const Sec SECS[] = {{"TAPE MACHINE", 60, 238, 260, 640}, {"OVERDRIVE", 280, 238, 580, 640}, {"PUSH", 600, 238, 820, 640},
                    {"THE WEB", 840, 238, 1050, 640}, {"OUTPUT", 1070, 238, 1340, 640}};
inline juce::Rectangle<float> secBox(const Sec &s) { return {s.x0, s.y0, s.x1 - s.x0, s.y1 - s.y0}; }
/* the knobs */
struct KnobAt { int param; float x, y; const char *name; float d; };
const KnobAt KNOBS[] = {
    {TAPE, 160, 362, "TAPE", KD},   {AGE, 160, 540, "AGE", KD},     {DRIVE, 357, 362, "DRIVE", KD_DRV}, {TONE, 503, 362, "TONE", KD_DRV},
    {PUSH, 710, 430, "", KD_BIG},   {MASS, 945, 362, "MASS", KD},   {CHAOS, 945, 540, "CHAOS", KD}, {SPREAD, 1205, 362, "SPREAD", KD},
    {MIX, 1132, 542, "MIX", KD_OUT}, {LEVEL, 1278, 542, "LEVEL", KD_OUT},
};
/* the display, the encoder, the footswitches (their axis), their LEDs */
const juce::Rectangle<float> OLED_R(744, 56, 424, 146);
const juce::Point<float> ENC_AT(1262, 129);
constexpr float FS_K = 1.8f, FS_Y = 790.0f, FS_LED_Y = 676.0f;
constexpr float FS_ON = 400.0f, FS_COL = 1000.0f;

bool hostMenu(juce::Component &c, const juce::MouseEvent &e, juce::RangedAudioParameter *p)
{
    if (!e.mods.isPopupMenu())
        return false;
    if (p)
        swtd::MidiLearn::showMenuFor(c, p);   /* MIDI Learn / Forget MIDI, then the host's menu */
    return true;
}
float pixelScale(juce::Graphics &g)
{
    float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    return juce::jlimit(0.25f, 4.0f, std::round(s * 4.0f) / 4.0f);
}

/* ---------------------------------------------------------------------------------- the knob --- */
class Knob : public juce::Component, public Panel::Live
{
public:
    Knob(Panel &p, int prm, float diameter, juce::String nm) : panel(p), index(prm), prmp(p.param(prm)), d(diameter), name(std::move(nm))
    {
        setRepaintsOnMouseActivity(false);
    }
    void paint(juce::Graphics &g) override
    {
        const float a = -0.75f * PI + 1.5f * PI * juce::jlimit(0.0f, 1.0f, shown);
        sui::paintKnob(g, getLocalBounds().toFloat().getCentre(), d * 0.9f, a, (juce::uint32)(getX() * 131 + getY() * 7919));
    }
    void poll() override
    {
        const float v = prmp ? prmp->getValue() : 0.0f;
        if (v != shown) {
            shown = v;
            repaint();
        }
    }
    bool hitTest(int x, int y) override { return getLocalBounds().toFloat().getCentre().getDistanceFrom({(float)x, (float)y}) < d * 0.55f; }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = hostMenu(*this, e, prmp);
        if (right || !prmp)
            return;
        startY = e.position.y;
        startV = prmp->getValue();
        swtd::gestureBegin(prmp);
        panel.touch(index);
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (right || !prmp)
            return;
        const float range = (e.mods.isShiftDown() ? 900.0f : 220.0f) * (d > KD * 1.2f ? 1.4f : 1.0f);
        prmp->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, startV + (startY - e.position.y) / range));
        panel.touch(index);
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        if (right) {
            right = false;
            return;
        }
        if (prmp)
            swtd::gestureEnd(prmp);
    }
    void mouseDoubleClick(const juce::MouseEvent &) override
    {
        if (prmp) {
            swtd::gestureBegin(prmp);
            prmp->setValueNotifyingHost(prmp->getDefaultValue());
            swtd::gestureEnd(prmp);
            panel.touch(index);
        }
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (!prmp)
            return;
        prmp->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, prmp->getValue() + w.deltaY * 0.05f));
        swtd::gestureTouch(this, prmp);
        panel.touch(index);
    }
    swtd::Found tip() const { return {prmp, index == PUSH ? juce::String("PUSH") : name}; }

private:
    Panel &panel;
    int index;
    juce::RangedAudioParameter *prmp;
    float d, shown = -1.0f, startY = 0.0f, startV = 0.0f;
    bool right = false;
    juce::String name;
};

/* --------------------------------------------------------------------------------- footswitch --- */
/* a 3PDT footswitch, traced (SCHALL&RAUM's); ON toggles, COLLAPSE works while it is held */
class FootSwitch : public juce::Component, public Panel::Live
{
public:
    FootSwitch(Panel &p, int prm) : panel(p), index(prm), prmp(p.param(prm)) {}
    void paint(juce::Graphics &g) override
    {
        auto img = sr_metal::footswitch(down, index == COLLAPSE ? 3 : 1, FACE, 2.0f * FS_K);
        g.setOpacity(1.0f);
        g.drawImage(img, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    }
    void poll() override {}
    bool hitTest(int x, int y) override
    {
        return juce::Point<float>(40.0f * FS_K, 60.0f * FS_K).getDistanceFrom({(float)x, (float)y}) < 34.0f * FS_K;
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (hostMenu(*this, e, prmp) || !prmp)
            return;
        down = true;
        swtd::gestureBegin(prmp);
        prmp->setValueNotifyingHost(index == COLLAPSE ? 1.0f : (prmp->getValue() > 0.5f ? 0.0f : 1.0f));
        swtd::gestureEnd(prmp);
        panel.touch(index);
        repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu() || !down)
            return;
        down = false;
        if (index == COLLAPSE && prmp) {
            swtd::gestureBegin(prmp);
            prmp->setValueNotifyingHost(0.0f);
            swtd::gestureEnd(prmp);
        }
        repaint();
    }
    swtd::Found tip() const { return {prmp, index == COLLAPSE ? "COLLAPSE" : "ON"}; }

private:
    Panel &panel;
    int index;
    juce::RangedAudioParameter *prmp;
    bool down = false;
};

/* an LED (the footswitches', the drive's) */
class Led : public juce::Component, public Panel::Live
{
public:
    std::function<float()> lit;
    void paint(juce::Graphics &g) override { sui::ledDot(g, getLocalBounds().toFloat().getCentre(), 4.6f, shown, AMBER); }
    void poll() override
    {
        const float l = lit ? lit() : 0.0f;
        if (std::abs(l - shown) > 0.02f) {
            shown = l;
            repaint();
        }
    }

private:
    float shown = -1.0f;
};

/* a row of LEDs: the drive under PUSH, the levels in and out */
class LedRow : public juce::Component, public Panel::Live
{
public:
    std::function<float()> value;   /* 0..1 */
    int n = 8;
    juce::String name;
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat();
        for (int i = 0; i < n; i++) {
            const float x = r.getX() + r.getWidth() * ((float)i + 0.5f) / (float)n;
            const bool top = i >= n - 2;
            sui::ledDot(g, {x, r.getCentreY()}, 3.0f, shown * (float)n > (float)i + 0.3f ? 1.0f : 0.0f,
                        top ? juce::Colour(0xffff3a1c) : AMBER);
        }
    }
    void poll() override
    {
        const float v = value ? juce::jlimit(0.0f, 1.0f, value()) : 0.0f;
        if (std::abs(v - shown) > 0.5f / (float)n) {
            shown = v;
            repaint();
        }
    }
    swtd::Found tip() const { return {nullptr, name}; }

private:
    float shown = -1.0f;
};

/* the PROGRAM encoder beside the display */
class Encoder : public juce::Component
{
public:
    Encoder(Panel &p) : panel(p) {}
    void paint(juce::Graphics &g) override
    {
        auto c = getLocalBounds().toFloat().getCentre();
        const float d = KD * 0.95f;
        g.setColour(sui::col::print.withAlpha(0.85f));
        for (int i = 0; i < 24; i++) {
            const float a0 = 2 * PI * (float)i / 24.0f, a1 = a0 + 2 * PI / 48.0f;
            juce::Path p;
            p.addCentredArc(c.x, c.y, d * 0.64f, d * 0.64f, 0.0f, a0, a1, true);
            g.strokePath(p, juce::PathStrokeType(1.2f));
        }
        sui::paintKnob(g, c, d, turn, 9191u, false);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        y0 = e.position.y;
        acc = 0;
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        const int k = (int)((y0 - e.position.y) / 22.0f);
        if (k != acc) {
            go(k - acc);
            acc = k;
        }
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mouseWasClicked() && !e.mods.isPopupMenu())
            panel.programMenu();
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override { go(swtd::wheelSteps(this, w)); }
    void go(int k)
    {
        turn += 0.45f * (float)k;
        repaint();
        panel.stepProgram(k);
    }
    swtd::Found tip() const { return {nullptr, "PROGRAM"}; }

private:
    Panel &panel;
    float y0 = 0.0f, turn = 0.3f;
    int acc = 0;
};

/* the drive's type: a rotary switch with five positions (click a name, or click/drag/scroll the knob) */
class TypeSwitch : public juce::Component, public Panel::Live
{
public:
    TypeSwitch(Panel &p) : panel(p), prmp(p.param(TYPE)) {}
    int current() const { return prmp ? (int)std::lround(prmp->convertFrom0to1(prmp->getValue())) : 0; }
    juce::Point<float> centre() const { return TYPE_AT - getPosition().toFloat(); }
    void paint(juce::Graphics &g) override { sui::paintKnob(g, centre(), TYPE_D, typeAngle(shown), 4242u); }
    void poll() override
    {
        const int t = current();
        if (t != shown) {
            shown = t;
            repaint();
        }
    }
    void set(int t)
    {
        if (!prmp)
            return;
        t = juce::jlimit(0, NTYPES - 1, t);
        swtd::gestureBegin(prmp);
        prmp->setValueNotifyingHost(prmp->convertTo0to1((float)t));
        swtd::gestureEnd(prmp);
        panel.touch(TYPE);
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (hostMenu(*this, e, prmp))
            return;
        y0 = e.position.y;
        moved = false;
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (std::abs(e.position.y - y0) > 18.0f) {
            set(current() + (e.position.y < y0 ? 1 : -1));
            y0 = e.position.y;
            moved = true;
        }
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (moved || e.mods.isPopupMenu() || !e.mouseWasClicked())
            return;
        int best = -1;   /* (a click on a name picks it; on the knob, the next one) */
        float bd = 22.0f;
        for (int t = 0; t < NTYPES; t++) {
            const float a = typeAngle(t);
            const juce::Point<float> lp(centre().x + std::sin(a) * TYPE_R * 1.22f, centre().y - std::cos(a) * TYPE_R * 1.08f);
            if (lp.getDistanceFrom(e.position) < bd) {
                bd = lp.getDistanceFrom(e.position);
                best = t;
            }
        }
        set(best >= 0 ? best : (current() + 1) % NTYPES);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override { set(current() + (swtd::wheelSteps(this, w))); }
    swtd::Found tip() const { return {prmp, "TYPE"}; }

private:
    Panel &panel;
    juce::RangedAudioParameter *prmp;
    int shown = -1;
    float y0 = 0.0f;
    bool moved = false;
};

/* the display: the program (or a touched control's value) on top; the web of masses on springs, live, on the left;
   the stereo field on the right: where the three bands sit, how wide it is */
class Oled : public juce::Component, public Panel::Live
{
public:
    explicit Oled(Panel &p) : panel(p) {}
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour(sui::col::oledBg);
        g.fillRect(r);
        auto in = r.reduced(r.getWidth() * 0.035f, r.getHeight() * 0.09f);
        auto mono = [&](float h) { return sui::font(sui::Face::mono, h); };
        /* the top line */
        auto head = in.removeFromTop(in.getHeight() * 0.25f);
        g.setColour(OLED);
        g.setFont(mono(head.getHeight() * 0.82f));
        g.drawText(top, head, juce::Justification::centredLeft, false);
        g.setColour(OLED.withAlpha(0.7f));
        g.drawText(topRight, head, juce::Justification::centredRight, false);
        g.setColour(OLED.withAlpha(0.35f));
        g.drawHorizontalLine((int)head.getBottom() + 2, in.getX(), in.getRight());
        in.removeFromTop(in.getHeight() * 0.08f);
        auto foot = in.removeFromBottom(in.getHeight() * 0.2f);
        auto web = in.removeFromLeft(in.getWidth() * 0.58f).reduced(4.0f, 2.0f);
        auto field = in.reduced(6.0f, 2.0f);

        /* the web: five masses on a line, springs between (and the ring, star and mesh ties as CHAOS adds them) */
        const float cy = web.getCentreY(), step = web.getWidth() / (float)NMASS;
        juce::Point<float> pt[NMASS];
        for (int i = 0; i < NMASS; i++)
            pt[i] = {web.getX() + step * ((float)i + 0.5f) + 0.28f * step * pos[i], cy + web.getHeight() * 0.4f * pos[(i + 2) % NMASS]};
        auto spring = [&](juce::Point<float> a, juce::Point<float> b, float alpha) {
            juce::Path p;
            const int coils = 7;
            const auto d = b - a;
            const float len = d.getDistanceFromOrigin();
            if (len < 1.0f)
                return;
            const juce::Point<float> nrm(-d.y / len, d.x / len);
            p.startNewSubPath(a);
            for (int k = 1; k < coils * 2; k++) {
                const float t = (float)k / (float)(coils * 2);
                p.lineTo(a + d * t + nrm * ((k % 2) ? 3.2f : -3.2f));
            }
            p.lineTo(b);
            g.setColour(OLED.withAlpha(alpha));
            g.strokePath(p, juce::PathStrokeType(1.0f));
        };
        for (int i = 0; i + 1 < NMASS; i++)
            spring(pt[i], pt[i + 1], 0.8f);
        const float ch = chaos;
        if (ch > 0.15f) {   /* (the ties CHAOS adds, faint: ring, star, mesh) */
            g.setColour(OLED.withAlpha(0.25f * juce::jlimit(0.0f, 1.0f, (ch - 0.15f) / 0.25f)));
            g.drawLine({pt[0], pt[NMASS - 1]}, 0.8f);
        }
        if (ch > 0.4f) {
            g.setColour(OLED.withAlpha(0.22f * juce::jlimit(0.0f, 1.0f, (ch - 0.4f) / 0.25f)));
            g.drawLine({pt[0], pt[2]}, 0.7f);
            g.drawLine({pt[0], pt[3]}, 0.7f);
        }
        if (ch > 0.65f) {
            g.setColour(OLED.withAlpha(0.2f * juce::jlimit(0.0f, 1.0f, (ch - 0.65f) / 0.25f)));
            g.drawLine({pt[1], pt[3]}, 0.6f);
            g.drawLine({pt[1], pt[4]}, 0.6f);
            g.drawLine({pt[2], pt[4]}, 0.6f);
        }
        const float mr = 2.4f + 2.6f * mass;   /* (heavier masses, bigger dots) */
        for (int i = 0; i < NMASS; i++) {
            g.setColour(OLED.withAlpha(0.18f));
            g.fillEllipse(juce::Rectangle<float>(mr * 3.4f, mr * 3.4f).withCentre(pt[i]));
            g.setColour(OLED);
            g.fillEllipse(juce::Rectangle<float>(mr * 2.0f, mr * 2.0f).withCentre(pt[i]));
        }

        /* the stereo field: L .. R, the width as a bar, the bands as dots (low, mid, high) */
        g.setColour(OLED.withAlpha(0.5f));
        g.setFont(mono(field.getHeight() * 0.2f));
        g.drawText("L", field.withWidth(12.0f), juce::Justification::centredLeft, false);
        g.drawText("R", field.withTrimmedLeft(field.getWidth() - 12.0f), juce::Justification::centredRight, false);
        auto lane = field.reduced(16.0f, 0.0f);
        const float mx = lane.getCentreX();
        g.drawVerticalLine((int)mx, lane.getY() + 2.0f, lane.getBottom() - 2.0f);
        g.setColour(OLED.withAlpha(0.35f));
        const float wpx = lane.getWidth() * 0.5f * width;
        g.fillRect(juce::Rectangle<float>(mx - wpx, lane.getCentreY() - 2.0f, 2.0f * wpx, 4.0f));
        g.setColour(OLED);
        g.fillEllipse(juce::Rectangle<float>(6.0f, 6.0f).withCentre({mx, lane.getY() + lane.getHeight() * 0.85f}));   /* (the bass, always in the middle) */
        for (int k = 0; k < NBANDS; k++) {
            const float y = lane.getY() + lane.getHeight() * (0.62f - 0.22f * (float)k);
            for (float sgn : {-1.0f, 1.0f})   /* (each band as wide as it is now, both sides) */
                g.fillEllipse(juce::Rectangle<float>(5.0f, 5.0f).withCentre({mx + sgn * pans[k] * lane.getWidth() * 0.5f, y}));
        }
        /* the foot line */
        g.setColour(OLED.withAlpha(0.75f));
        g.setFont(mono(foot.getHeight() * 0.8f));
        g.drawText(bottom, foot, juce::Justification::centred, false);
        sui::oledGlass(g, r);
    }
    void poll() override
    {
        auto &proc = panel.proc;
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        juce::String t, tr, b;
        if (now - panel.shownAt < SHOW_FOR && panel.shownParam >= 0) {
            const int i = panel.shownParam;
            char txt[32];
            paramText(i, proc.apvts.getRawParameterValue(PARAMS[i].id)->load(), txt, sizeof txt);
            t = juce::String(PARAMS[i].name).toUpperCase();
            tr = txt;
        } else {
            t = juce::String(proc.getCurrentProgram() + 1).paddedLeft('0', 2) + " " + proc.getProgramName(proc.getCurrentProgram());
            tr = proc.apvts.getRawParameterValue("on")->load() > 0.5f ? "ON" : "BYPASS";
        }
        const int dn = (int)std::lround(proc.driveNow.load() * 100.0f), wd = (int)std::lround(proc.widthNow.load() * 100.0f);
        b = "DRIVE " + juce::String(dn) + "%   WIDTH " + juce::String(wd) + "%";
        bool change = t != top || tr != topRight || b != bottom;
        for (int i = 0; i < NMASS; i++) {
            const float v = proc.mass[(size_t)i].load();
            change |= std::abs(v - pos[i]) > 0.004f;
            pos[i] = v;
        }
        for (int k = 0; k < NBANDS; k++) {
            const float v = proc.pans[(size_t)k].load();
            change |= std::abs(v - pans[k]) > 0.004f;
            pans[k] = v;
        }
        const float w = proc.widthNow.load(), c = proc.apvts.getRawParameterValue("chaos")->load(),
                    m = proc.apvts.getRawParameterValue("mass")->load();
        change |= std::abs(w - width) > 0.004f || c != chaos || m != mass;
        width = w;
        chaos = c;
        mass = m;
        top = t;
        topRight = tr;
        bottom = b;
        if (change)
            repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mouseWasClicked() && !e.mods.isPopupMenu())
            panel.programMenu();
    }
    swtd::Found tip() const { return {nullptr, "DISPLAY"}; }

private:
    Panel &panel;
    juce::String top, topRight, bottom;
    float pos[NMASS] = {}, pans[NBANDS] = {}, width = 0.0f, chaos = 0.0f, mass = 0.0f;
};
} // namespace

/* ======================================================================================= panel === */
Panel::DreckPanel(DreckProcessor &p) : proc(p)
{
    setOpaque(true);
    build();
    startTimerHz(30);
}

Panel::~DreckPanel() { stopTimer(); }

juce::RangedAudioParameter *Panel::param(int i) const { return proc.apvts.getParameter(DreckProcessor::paramId(i)); }

template <class T, class... A> T *Panel::add(A &&...a)
{
    auto c = std::make_unique<T>(std::forward<A>(a)...);
    T *raw = c.get();
    addAndMakeVisible(*raw);
    if (auto *l = dynamic_cast<Live *>(raw))
        live.push_back(l);
    parts.push_back(std::move(c));
    return raw;
}

void Panel::build()
{
    for (auto &k : KNOBS) {
        auto *c = add<Knob>(*this, k.param, k.d, juce::String(k.name));
        c->setBounds(juce::Rectangle<float>(k.d * 1.32f + 18.0f, k.d * 1.32f + 18.0f).withCentre({k.x, k.y}).toNearestInt());
    }
    /* the footswitches: placed by their axis */
    for (auto [prm, x] : {std::pair{(int)ON, FS_ON}, {(int)COLLAPSE, FS_COL}}) {
        auto *f = add<FootSwitch>(*this, prm);
        f->setBounds(juce::Rectangle<float>(x - 40.0f * FS_K, FS_Y - 60.0f * FS_K, 88.0f * FS_K, 106.0f * FS_K).toNearestInt());
        auto *l = add<Led>();
        auto *pp = param(prm);
        l->lit = [pp] { return pp->getValue() > 0.5f ? 1.0f : 0.0f; };
        l->setBounds(juce::Rectangle<int>(30, 30).withCentre({(int)x, (int)FS_LED_Y}));
    }
    /* the drive under PUSH; the levels between the footswitches */
    {
        auto *r = add<LedRow>();
        r->n = 8;
        r->name = "PUSH";
        r->value = [this] { return proc.driveNow.load(); };
        r->setBounds(juce::Rectangle<int>(150, 22).withCentre({710, 568}));
    }
    for (int k = 0; k < 2; k++) {
        auto *r = add<LedRow>();
        r->n = 10;
        r->name = k ? "OUT" : "IN";
        r->value = [this, k] {
            const float lv = k ? proc.meterOut.load() : proc.meterIn.load();
            return lv > 1e-5f ? (20.0f * std::log10(lv) + 42.0f) / 42.0f : 0.0f;   /* (-42 .. 0 dBFS) */
        };
        r->setBounds(juce::Rectangle<int>(200, 22).withCentre({720, 762 + 40 * k}));
    }
    add<Oled>(*this)->setBounds(OLED_R.toNearestInt());
    add<TypeSwitch>(*this)->setBounds(juce::Rectangle<float>(TYPE_R * 2.9f, TYPE_R * 2.3f).withCentre(TYPE_AT.translated(0.0f, -10.0f)).toNearestInt());
    add<Encoder>(*this)->setBounds(juce::Rectangle<float>(KD * 1.45f + 18.0f, KD * 1.45f + 18.0f).withCentre(ENC_AT).toNearestInt());
}

void Panel::touch(int prm)
{
    shownParam = prm;
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
}

void Panel::stepProgram(int d)
{
    const int n = proc.programCount();
    if (n > 0)
        proc.setCurrentProgram((juce::jlimit(0, n - 1, proc.getCurrentProgram()) + d + n) % n);
    shownParam = -1;
    shownAt = -10.0;
}

void Panel::programMenu()
{
    juce::PopupMenu m, user;
    const int cur = proc.getCurrentProgram();
    for (int i = 0; i < numPresets(); i++)
        m.addItem(1 + i, presetName(i), true, i == cur);
    std::map<juce::String, juce::PopupMenu> cats;
    for (size_t i = 0; i < proc.userPresets.size(); i++) {
        const int idx = numPresets() + (int)i;
        auto &c = proc.userCategories[i];
        if (c.isEmpty())
            user.addItem(1 + idx, proc.userPresets[i].name, true, idx == cur);
        else
            cats[c].addItem(1 + idx, proc.userPresets[i].name, true, idx == cur);
    }
    for (auto &[name, sub] : cats)
        user.addSubMenu(name, sub);
    if (proc.userPresets.size() > 0) {
        m.addSeparator();
        m.addSubMenu("Your sounds", user);
    }
    m.addSeparator();
    m.addItem(9001, "Save as ...");
    m.addItem(9002, "Import presets ...");
    m.addItem(9003, "Open the preset folder");
    juce::Component::SafePointer<Panel> self(this);
    m.showMenuAsync(juce::PopupMenu::Options(), [self](int r) {
        if (!self || r <= 0)
            return;
        if (r == 9001)
            self->saveDialog();
        else if (r == 9002) {
            self->chooser = std::make_unique<juce::FileChooser>("Import DRECKSCHLEUDER presets", juce::File(), "*.dreck");
            self->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
                                           juce::FileBrowserComponent::canSelectMultipleItems,
                                       [self](const juce::FileChooser &fc) {
                                           if (!self)
                                               return;
                                           auto dir = DreckProcessor::presetFolder();
                                           dir.createDirectory();
                                           for (auto &f : fc.getResults())
                                               f.copyFileTo(dir.getChildFile(f.getFileName()));
                                           self->proc.loadUserPresets();
                                       });
        } else if (r == 9003) {
            auto dir = DreckProcessor::presetFolder();
            dir.createDirectory();
            dir.revealToUser();
        } else
            self->proc.setCurrentProgram(r - 1);
        self->shownAt = -10.0;
    });
}

void Panel::saveDialog()
{
    if (dialog != nullptr)
        return;
    auto *w = new juce::AlertWindow("Save the sound", "A name for it:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor("name", proc.getProgramName(proc.getCurrentProgram()));
    w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    dialog = w;
    juce::Component::SafePointer<Panel> self(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([self, w](int r) {
                           if (self && r == 1)
                               self->proc.writePreset(w->getTextEditorContents("name"));
                       }),
                       true);
}

void Panel::pollAll()
{
    for (auto *l : live)
        l->poll();
}

void Panel::timerCallback()
{
    for (auto *l : live)
        l->poll();
    if (const int gen = sui::knobGeneration(); gen != knobGen) {
        knobGen = gen;
        for (auto *c : getChildren())
            c->repaint();
    }
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (lastResize > 0.0 && now - lastResize > 0.25) {
        lastResize = 0.0;
        bgScale = 0.0f;
        repaint();
    }
}

void Panel::resized() { lastResize = juce::Time::getMillisecondCounterHiRes() * 0.001; }

std::vector<szoom::Section> Panel::zoomSections()
{
    std::vector<szoom::Section> v;
    for (auto &s : SECS) {
        auto a = secBox(s);
        const float w = sui::textWidth(sui::font(sui::Face::wide, 13.0f).withExtraKerningFactor(0.45f), s.title) + 24.0f;
        v.push_back({a, juce::Rectangle<float>(w, 20.0f).withCentre({a.getCentreX(), a.getY() + 13.0f})});
    }
    return v;
}

/* ------------------------------------------------------------------------------- the picture --- */
void Panel::paint(juce::Graphics &g)
{
    const float sc = pixelScale(g);
    if (bg.isNull() || (bgScale != sc && lastResize == 0.0)) {
        bg = juce::Image(juce::Image::RGB, (int)std::lround(W * sc), (int)std::lround(H * sc), true, juce::SoftwareImageType());   /* (in memory: on Windows a GPU picture would not take the stripe written into its pixels) */
        juce::Graphics gg(bg);
        gg.addTransform(juce::AffineTransform::scale(sc));
        bgScale = sc;
        renderBackground(gg);
    }
    g.drawImage(bg, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}


/* The stripe: a printed band right through the middle of the display, the name knocked out of it so the coat shows
   through, as on the classic green overdrives. Screen-printed: flat ink that bites a little unevenly into the coat's
   grain (the grain shows through), rubbed back at the band's edges and where hands go, a few scratches through it.
   Drawn straight into the background picture's pixels, after the powder coat. */
namespace
{
const juce::Colour STRIPE{0xffd9a52c};
constexpr float BAND_Y0 = 96.0f, BAND_Y1 = 162.0f;   /* (centred on the display, y 129) */
float hash2(int x, int y, int seed)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
}
float vnoise(float x, float y, int seed)   /* value noise, 0..1 */
{
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    const float a = hash2(ix, iy, seed), b = hash2(ix + 1, iy, seed), c = hash2(ix, iy + 1, seed), d = hash2(ix + 1, iy + 1, seed);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
/* (made fresh each time the picture is drawn - never kept in a static: fonts in statics made FL Studio hang on close) */
juce::Typeface::Ptr stripeFace()
{
    return juce::Typeface::createSystemTypefaceFor(BinaryData::ArchivoBlackRegular_ttf, BinaryData::ArchivoBlackRegular_ttfSize);
}
}

void Panel::printStripe(juce::Graphics &g, float sc)
{
    juce::ignoreUnused(g);
    auto *img = &bg;   /* (the picture being painted: the software renderer has already written the coat into it) */
    if (img == nullptr || img->isNull())
        return;
    const int iw = img->getWidth(), ih = img->getHeight();
    /* the masks: the band (and its two thin lines), the name, the scratches */
    juce::Image band = swtd::picture(juce::Image::SingleChannel, iw, ih, true), name(juce::Image::SingleChannel, iw, ih, true),
        scr(juce::Image::SingleChannel, iw, ih, true);
    {
        juce::Graphics m(band);
        m.addTransform(juce::AffineTransform::scale(sc));
        juce::Path face;
        face.addRoundedRectangle(FACEAREA, 28.0f);
        m.reduceClipRegion(face);
        m.setColour(juce::Colours::white);
        m.fillRect(juce::Rectangle<float>(0, BAND_Y0, (float)W, BAND_Y1 - BAND_Y0));
        m.fillRect(juce::Rectangle<float>(0, BAND_Y0 - 9.0f, (float)W, 1.6f));
        m.fillRect(juce::Rectangle<float>(0, BAND_Y1 + 7.5f, (float)W, 1.6f));
    }
    {
        juce::Graphics m(name);
        juce::GlyphArrangement ga;
        ga.addLineOfText(juce::Font(juce::FontOptions(stripeFace()).withHeight(100.0f)).withExtraKerningFactor(0.03f), "DRECKSCHLEUDER", 0, 0);
        juce::Path p;
        ga.createPath(p);
        auto bb = p.getBounds();
        const juce::Rectangle<float> box(74, BAND_Y0 + 9.0f, 600, BAND_Y1 - BAND_Y0 - 18.0f);
        const float k = juce::jmin(box.getWidth() / bb.getWidth(), box.getHeight() / bb.getHeight());
        p.applyTransform(juce::AffineTransform::translation(-bb.getCentreX(), -bb.getCentreY())
                             .scaled(k)
                             .sheared(-0.2f, 0.0f)
                             .translated(box.getCentreX(), box.getCentreY())
                             .scaled(sc));
        m.setColour(juce::Colours::white);
        m.fillPath(p);
    }
    {
        juce::Graphics m(scr);
        m.addTransform(juce::AffineTransform::scale(sc));
        juce::Random r(9001);
        for (int i = 0; i < 46; i++) {
            const float x = r.nextFloat() * (float)W, y = BAND_Y0 - 10.0f + r.nextFloat() * (BAND_Y1 - BAND_Y0 + 20.0f);
            const float a = (r.nextFloat() - 0.5f) * 0.6f, len = 15.0f + r.nextFloat() * 110.0f;
            m.setColour(juce::Colours::white.withAlpha(0.4f + 0.6f * r.nextFloat()));
            m.drawLine(x, y, x + len * std::cos(a), y + len * std::sin(a), 0.55f);
        }
    }
    juce::Image::BitmapData bd(*img, juce::Image::BitmapData::readWrite), bb(band, juce::Image::BitmapData::readOnly),
        nb(name, juce::Image::BitmapData::readOnly), sb(scr, juce::Image::BitmapData::readOnly);
    const int y0 = juce::jmax(0, (int)((BAND_Y0 - 12.0f) * sc)), y1 = juce::jmin(ih, (int)((BAND_Y1 + 12.0f) * sc));
    /* the coat's mean brightness in the band, for its grain showing through */
    double sum = 0.0;
    int cnt = 0;
    for (int y = y0; y < y1; y += 3)
        for (int x = 0; x < iw; x += 3) {
            sum += bd.getPixelColour(x, y).getPerceivedBrightness();
            ++cnt;
        }
    const float mean = (float)juce::jmax(0.02, sum / juce::jmax(1, cnt));
    const float u = 1.0f / sc;   /* (noise in panel units, the same at any window size) */
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < iw; x++) {
            float cov = bb.getPixelColour(x, y).getFloatAlpha() * (1.0f - nb.getPixelColour(x, y).getFloatAlpha());
            if (cov <= 0.002f)
                continue;
            const float px = (float)x * u, py = (float)y * u;
            /* the ink's edge bites unevenly; the density varies a touch */
            if (cov < 0.98f)
                cov = juce::jlimit(0.0f, 1.0f, (cov - 0.5f + 0.35f * (vnoise(px * 1.3f, py * 1.3f, 3) - 0.5f)) * 2.2f + 0.5f);
            float dens = 0.9f + 0.08f * vnoise(px * 0.35f, py * 0.35f, 4);
            /* worn: patches where hands go, and along the band's edges */
            const float big = vnoise(px / 70.0f, py / 70.0f, 5) * 0.65f + vnoise(px / 14.0f, py / 14.0f, 6) * 0.35f;
            const float dEdge = juce::jmin(std::abs(py - BAND_Y0), std::abs(py - BAND_Y1));
            /* (worn ink comes off in flakes with hard edges, never as a soft smudge) */
            const float edgeWear = dEdge < 3.0f && vnoise(px * 0.45f, py * 0.45f, 7) > 0.5f + 0.15f * dEdge ? 1.0f : 0.0f;
            const float wear = juce::jlimit(0.0f, 1.0f, (big - 0.68f + 0.07f * (vnoise(px * 0.9f, py * 0.9f, 8) - 0.5f)) * 45.0f) + edgeWear;
            cov *= dens * (1.0f - juce::jlimit(0.0f, 0.95f, wear)) * (1.0f - 0.9f * sb.getPixelColour(x, y).getFloatAlpha());
            const auto under = bd.getPixelColour(x, y);
            const float grain = 0.86f + 0.14f * under.getPerceivedBrightness() / mean;
            const auto ink = STRIPE.withMultipliedBrightness(juce::jlimit(0.6f, 1.15f, grain));
            bd.setPixelColour(x, y, under.interpolatedWith(ink, juce::jlimit(0.0f, 1.0f, cov)));
        }
}

void Panel::renderBackground(juce::Graphics &g)
{
    const float sc = bgScale > 0.0f ? bgScale : 1.0f;
    /* the desk behind it, the pedal's shadow on it */
    g.fillAll(juce::Colour(0xff0c0c0b));
    for (int i = 0; i < 6; i++) {
        g.setColour(juce::Colour(0x18000000));
        g.fillRoundedRectangle(ENC.translated(-3.0f - 2.0f * (float)i, 5.0f + 2.5f * (float)i), 40.0f);
    }
    /* the die-cast edge: darker, a bevel catching the lamp at the top right */
    juce::ColourGradient edge(FACE.brighter(0.35f), ENC.getRight(), ENC.getY(), FACE.darker(0.75f), ENC.getX(), ENC.getBottom(), false);
    g.setGradientFill(edge);
    g.fillRoundedRectangle(ENC, 40.0f);
    g.setColour(FACE.darker(0.4f));
    g.fillRoundedRectangle(FACEAREA.expanded(3.0f), 30.0f);
    g.setColour(FACE);
    g.fillRoundedRectangle(FACEAREA, 28.0f);
    /* the sections: a band round each, the plate darker inside it */
    for (auto &s : SECS) {
        auto r = secBox(s);
        g.setColour(BAND);
        g.fillRoundedRectangle(r.expanded(4.0f), 14.0f);
        g.setColour(PLATE);
        g.fillRoundedRectangle(r, 12.0f);
        g.setColour(juce::Colour(0x22000000));
        g.drawRoundedRectangle(r.reduced(0.6f), 12.0f, 1.2f);
    }
    /* the display's bezel */
    g.setColour(juce::Colour(0xff0a0a09));
    g.fillRoundedRectangle(OLED_R.expanded(7.0f), 6.0f);
    g.setColour(juce::Colour(0x30ffffff));
    g.drawRoundedRectangle(OLED_R.expanded(7.0f), 6.0f, 0.8f);
    /* the powder coat over everything painted so far (the lamp upper right mirrored in it), clipped to the face */
    {
        juce::Graphics::ScopedSaveState ss(g);
        juce::Path clip;
        clip.addRoundedRectangle(FACEAREA, 28.0f);
        g.reduceClipRegion(clip);
        sui::powderCoat(g, FACEAREA, sc, FACE, false);
    }
    /* the print: the stripe with the name (screen-printed, on the coat), the sections' titles */
    printStripe(g, sc);
    sui::print(g, "TAPE  //  OVERDRIVE  //  CHAOS  //  STEREO SPREAD", juce::Rectangle<float>(72, 66, 640, 14), 10.0f,
               juce::Justification::centredLeft, sui::col::printDim, 0.2f);
    for (auto &s : SECS) {
        auto r = secBox(s);
        sui::print(g, s.title, juce::Rectangle<float>(r.getX(), r.getY() + 5.0f, r.getWidth(), 16.0f), 13.0f, juce::Justification::centred,
                   sui::col::print, 0.45f);
    }
    /* each knob's dial and name */
    for (auto &k : KNOBS) {
        const juce::Point<float> c(k.x, k.y);
        sui::dial(g, c, k.d, true);
        if (k.name[0])
            sui::print(g, k.name, juce::Rectangle<float>(c.x - 70.0f, c.y - k.d * 0.9f - 9.0f, 140.0f, 14.0f), 11.5f,
                       juce::Justification::centred, sui::col::print, 0.12f);
    }
    /* PUSH: what it moves, under the drive LEDs */
    sui::print(g, "DRIVE + CHAOS + SPREAD", juce::Rectangle<float>(620, 590, 180, 14), 9.0f, juce::Justification::centred, sui::col::printDim, 0.08f);
    /* small notes in the sections */
    sui::print(g, "LIGHT: NERVOUS   HEAVY: DIRTY", juce::Rectangle<float>(840, 612, 210, 12), 9.0f, juce::Justification::centred, sui::col::printDim, 0.06f);
    sui::print(g, "THE BASS STAYS MONO", juce::Rectangle<float>(1070, 612, 270, 12), 9.0f, juce::Justification::centred, sui::col::printDim, 0.06f);
    sui::print(g, "WOW + FLUTTER", juce::Rectangle<float>(60, 612, 200, 12), 9.0f, juce::Justification::centred, sui::col::printDim, 0.06f);
    /* the type switch: its five positions round it, a tick to each, its name under it */
    for (int t = 0; t < NTYPES; t++) {
        const float a = typeAngle(t), sx = std::sin(a), cy = -std::cos(a);
        g.setColour(sui::col::print.withAlpha(0.8f));
        g.drawLine(TYPE_AT.x + sx * TYPE_D * 0.56f, TYPE_AT.y + cy * TYPE_D * 0.56f, TYPE_AT.x + sx * TYPE_D * 0.7f, TYPE_AT.y + cy * TYPE_D * 0.7f, 1.4f);
        const juce::Point<float> lp(TYPE_AT.x + sx * TYPE_R * 1.22f, TYPE_AT.y + cy * TYPE_R * 1.08f - 2.0f);
        sui::print(g, TYPE_NAMES[t], juce::Rectangle<float>(64, 13).withCentre(lp), 9.5f, juce::Justification::centred, sui::col::print, 0.06f);
    }
    sui::print(g, "TYPE", juce::Rectangle<float>(TYPE_AT.x - 60.0f, TYPE_AT.y + 44.0f, 120.0f, 14.0f), 11.5f, juce::Justification::centred, sui::col::print, 0.12f);
    /* the footswitches' names */
    sui::print(g, "ON", juce::Rectangle<float>(FS_ON - 80.0f, FS_LED_Y + 14.0f, 160.0f, 16.0f), 13.0f, juce::Justification::centred, sui::col::print, 0.3f);
    sui::print(g, "BYPASS", juce::Rectangle<float>(FS_ON - 80.0f, FS_LED_Y + 31.0f, 160.0f, 12.0f), 8.0f, juce::Justification::centred, sui::col::printDim, 0.1f);
    sui::print(g, "COLLAPSE", juce::Rectangle<float>(FS_COL - 90.0f, FS_LED_Y + 14.0f, 180.0f, 16.0f), 13.0f, juce::Justification::centred, sui::col::print, 0.3f);
    sui::print(g, "HOLD: THE WEB GOES WILD", juce::Rectangle<float>(FS_COL - 100.0f, FS_LED_Y + 31.0f, 200.0f, 12.0f), 8.0f, juce::Justification::centred,
               sui::col::printDim, 0.1f);
    /* the meters' names */
    sui::print(g, "IN", juce::Rectangle<float>(588, 755, 30, 14), 9.0f, juce::Justification::centredRight, sui::col::print, 0.1f);
    sui::print(g, "OUT", juce::Rectangle<float>(578, 795, 40, 14), 9.0f, juce::Justification::centredRight, sui::col::print, 0.1f);
    sui::print(g, "PROGRAM", juce::Rectangle<float>(ENC_AT.x - 60.0f, ENC_AT.y + 62.0f, 120.0f, 12.0f), 9.0f, juce::Justification::centred,
               sui::col::printDim, 0.15f);
    /* the jacks' names along the top edge (the jacks themselves sit on the box's top side) */
    sui::print(g, "OUT  L / R", juce::Rectangle<float>(80, 34, 200, 12), 9.0f, juce::Justification::centredLeft, sui::col::printDim, 0.15f);
    sui::print(g, "IN  L / R", juce::Rectangle<float>(1120, 34, 200, 12), 9.0f, juce::Justification::centredRight, sui::col::printDim, 0.15f);
    sui::print(g, "IN > TAPE > DRIVE > THE WEB > SPREAD > OUT", juce::Rectangle<float>(70, 826, 500, 12), 9.0f, juce::Justification::centredLeft,
               sui::col::printDim, 0.12f);
    sui::print(g, "RIGHT CLICK: MIDI LEARN", juce::Rectangle<float>(560, 826, 280, 12), 9.0f, juce::Justification::centred, sui::col::printDim, 0.12f);
    /* four screws in the corners */
    for (auto p : {juce::Point<float>(58, 52), {1342, 52}, {58, 848}, {1342, 848}})
        fb_art::screw(g, p, 7.0f, (juce::uint32)(p.x * 3 + p.y), true);
    /* the maker's tag, bottom right */
    {
        auto tag = swtd::soft(juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize));
        if (tag.isValid()) {
            g.setOpacity(0.85f);
            g.drawImage(tag, juce::Rectangle<float>(1150, 812, 160, 38), juce::RectanglePlacement::centred);
            g.setOpacity(1.0f);
        }
    }
    /* dust between the parts, a few grains, never on them */
    {
        juce::Random rnd(4711);
        for (int i = 0; i < 170; i++) {
            const juce::Point<float> p(FACEAREA.getX() + rnd.nextFloat() * FACEAREA.getWidth(), FACEAREA.getY() + rnd.nextFloat() * FACEAREA.getHeight());
            bool onPart = OLED_R.expanded(10.0f).contains(p) || p.getDistanceFrom(ENC_AT) < 60.0f || p.getDistanceFrom(TYPE_AT) < 45.0f;
            for (auto &k : KNOBS)
                onPart |= p.getDistanceFrom({k.x, k.y}) < k.d * 0.75f;
            for (float x : {FS_ON, FS_COL})
                onPart |= p.getDistanceFrom({x, FS_Y}) < 80.0f;
            if (onPart || !FACEAREA.reduced(20.0f).contains(p))
                continue;
            const float s = 0.25f + rnd.nextFloat() * 0.45f;
            g.setColour(juce::Colour(0xffcac5ba).withAlpha(0.15f + 0.28f * rnd.nextFloat()));
            g.fillEllipse(p.x - s, p.y - s, 2 * s, 2 * s);
        }
    }
}

/* ======================================================================================= editor === */
DreckEditor::DreckEditor(DreckProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, DreckPanel::W, DreckPanel::H);
    zoom.setSections(panel.zoomSections());
    const double W = DreckPanel::W, H = DreckPanel::H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const double first = juce::jmin(1.0, 0.7 * area.getWidth() / W, 0.7 * area.getHeight() / H);
    const double last = winsize::last("DRECKSCHLEUDER", -1.0);
    const auto sc = winmath::start(W, H, area.getWidth(), area.getHeight(), proc.uiScaleSet.load(), (double)proc.uiScale.load(), last > 0.0 ? last : first);
    setResizable(true, true);
    setResizeLimits((int)(W * 0.35), (int)(H * 0.35), (int)(W * sc.most), (int)(H * sc.most));
    getConstrainer()->setFixedAspectRatio(W / H);
    sized = true;
    setSize((int)std::lround(W * sc.start), (int)std::lround(H * sc.start));
    help.withManual(kManual, juce::String::fromUTF8("DRECKSCHLEUDER"));
    addAndMakeVisible(help);
    help.kofiSide(-1);   /* Ko-fi between PROGRAM and the ? */
    help.place(0.9657f, 0.215f, 0.02f);
    swtd::fitToScreen(*this);
    tips.setFinder([](juce::Component &c, juce::Point<int>) -> swtd::Found {
        if (auto *k = dynamic_cast<Knob *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<FootSwitch *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<LedRow *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<Encoder *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<Oled *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<TypeSwitch *>(&c)) return k->tip();
        return {};
    });
}

void DreckEditor::setScaleFactor(float newScale)
{
    AudioProcessorEditor::setScaleFactor(newScale);
    const double W = DreckPanel::W, H = DreckPanel::H;
    auto &ds = juce::Desktop::getInstance().getDisplays();
    const auto *d = isShowing() ? ds.getDisplayForRect(getScreenBounds()) : ds.getPrimaryDisplay();
    if (d != nullptr) {
        const double eff = juce::jmax(1.0, (double)newScale / juce::jmax(0.25, d->scale > 0.0 ? d->scale : 1.0));
        const auto a = d->userArea;
        const double most = juce::jmax(0.35, juce::jmin((a.getWidth() - 40.0) / W, (a.getHeight() - 90.0) / H) / eff);
        setResizeLimits((int)(W * 0.35), (int)(H * 0.35), (int)(W * most), (int)(H * most));
    }
    swtd::fitToScreen(*this);
}

void DreckEditor::resized()
{
    help.place(0.9657f, 0.215f, 0.02f);
    const float s = (float)getWidth() / (float)DreckPanel::W;
    zoom.resized();
    if (!sized)
        return;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("DRECKSCHLEUDER", (double)s);
}

namespace { struct UiKeep {
    juce::SharedResourcePointer<sui::Resources> r0;
};

} // namespace

juce::AudioProcessorEditor *DreckProcessor::createEditor() {
    /* the drawn panel (knobs, keys, textures) kept while the plugin is loaded, not only while a window is open:
       closing and opening the editor draws nothing again (freed with this instance, on the message thread) */
    if (!uiKeep) uiKeep = std::make_shared<UiKeep>(); return new DreckEditor(*this); }
