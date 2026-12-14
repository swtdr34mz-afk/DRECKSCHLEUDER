/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (DRECKSCHLEUDER) */
/* A picture of the editor (a PNG), without a window: for checking the panel's drawing. Before it, the processor runs
 * as a host drives it (notes, state out and in). Right-click on every knob must change nothing (the host's menu).
 *   DreckShot out.png [scale] [program]      ZOOM=n: section n alone */
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "ui/SaunaUi.h"
#include "testloop.h"

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String out = argc > 1 ? argv[1] : "shot.png";
    float scale = argc > 2 ? (float)std::atof(argv[2]) : 1.0f;
    int prog = argc > 3 ? std::atoi(argv[3]) : 1;
    DreckProcessor proc;
    proc.setCurrentProgram(prog);
    {   /* the loop through it, as a host plays it; the state out and in */
        proc.setPlayConfigDetails(2, 2, 48000.0, 512);
        proc.prepareToPlay(48000.0, 512);
        std::vector<float> L, R;
        sig::loop(L, R, 48000.0f, 3.0f);
        juce::AudioBuffer<float> buf(2, 512);
        float peak = 0.0f;
        for (size_t at = 0; at + 512 <= L.size(); at += 512) {
            juce::MidiBuffer m;
            buf.copyFrom(0, 0, L.data() + at, 512);
            buf.copyFrom(1, 0, R.data() + at, 512);
            proc.processBlock(buf, m);
            peak = juce::jmax(peak, buf.getMagnitude(0, 512));
        }
        juce::MemoryBlock st;
        proc.getStateInformation(st);
        proc.setStateInformation(st.getData(), (int)st.getSize());
        std::printf("processed: peak %.3f, state %d bytes\n", peak, (int)st.getSize());
    }
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    std::printf("first window: %d x %d\n", ed->getWidth(), ed->getHeight());
    ed->setSize(DreckPanel::W, DreckPanel::H);
    DreckPanel *panel = nullptr;
    for (auto *c : ed->getChildren())
        if (auto *p = dynamic_cast<DreckPanel *>(c))
            panel = p;
    if (panel)
        panel->pollAll();
    /* right-clicks change nothing (RIGHTCLICK=1: the menus need a window manager, a bare Xvfb has none) */
    if (panel && std::getenv("RIGHTCLICK")) {
        int changed = 0;
        std::vector<float> before;
        for (int i = 0; i < drk::NPARAMS; i++)
            before.push_back(panel->param(i)->getValue());
        for (auto *c : panel->getChildren()) {
            auto mods = juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier);
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            juce::Point<float> pos = c->getLocalBounds().getCentre().toFloat();
            juce::MouseEvent e(src, pos, mods, 1.0f, 0, 0, 0, 0, c, c, juce::Time::getCurrentTime(), pos, juce::Time::getCurrentTime(), 1, false);
            if (c->isVisible() && dynamic_cast<juce::Button *>(c) == nullptr) {
                c->mouseDown(e);
                c->mouseUp(e);
            }
        }
        for (int i = 0; i < drk::NPARAMS; i++)
            changed += panel->param(i)->getValue() != before[(size_t)i];
        std::printf("right-clicks changed %d parameters\n", changed);
    }
    {   /* the knobs' pictures come from a background pool: paint once, let it finish, then the real picture */
        juce::Image warm(juce::Image::ARGB, (int)(DreckPanel::W * scale), (int)(DreckPanel::H * scale), true);
        juce::Graphics g(warm);
        g.addTransform(juce::AffineTransform::scale(scale));
        ed->paintEntireComponent(g, true);
        int last = -1;
        juce::Thread::sleep(1500);
        for (int i = 0; i < 100 && sui::knobGeneration() != last; i++) {
            last = sui::knobGeneration();
            juce::Thread::sleep(300);
        }
    }
    juce::Image img(juce::Image::ARGB, (int)(DreckPanel::W * scale), (int)(DreckPanel::H * scale), true);
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale));
        ed->paintEntireComponent(g, true);
    }
    if (std::getenv("KTEST")) {
        for (float dd : {66.06f, 73.4f})
            for (int i = 0; i < 8; i++) {
                juce::Image t(juce::Image::ARGB, 120, 120, true);
                { juce::Graphics g(t); g.fillAll(juce::Colour(0xff808080)); sui::paintKnob(g, {60, 60}, dd, -2.4f + 0.6f * i, 4242u); }
                double m = 0; for (int y = 50; y < 70; y++) for (int x = 40; x < 80; x++) m += t.getPixelAt(x, y).getBrightness();
                std::printf("d %.1f a %.1f mean %.3f\n", dd, -2.4f + 0.6f * i, m / 800);
            }
    }
    if (std::getenv("DUMP") && panel) {
        std::function<void(juce::Component &, int)> dump = [&](juce::Component &c, int dpt) {
            auto b = c.getBoundsInParent();
            if (b.intersects(juce::Rectangle<int>(800, 750, 130, 130)) || dpt == 0)
                std::printf("%*s%s %d,%d %dx%d op%d a%.2f\n", dpt * 2, "", typeid(c).name(), b.getX(), b.getY(), b.getWidth(), b.getHeight(), c.isOpaque(), c.getAlpha());
            for (auto *ch : c.getChildren()) dump(*ch, dpt + 1);
        };
        dump(*panel, 0);
    }
    if (std::getenv("HIDPI")) {   /* the host's HiDPI scale: the scaled window must fit the screen */
        auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        for (float hs : {1.0f, 1.5f, 2.0f, 3.0f}) {
            ed->setScaleFactor(hs);
            std::printf("host scale %.1f: editor %dx%d -> on screen %.0fx%.0f, screen %dx%d (display scale %.2f)\n", hs, ed->getWidth(), ed->getHeight(),
                        ed->getWidth() * hs, ed->getHeight() * hs, d->userArea.getWidth(), d->userArea.getHeight(), d->scale);
        }
    }
    if (auto *z = std::getenv("ZOOM"); z && panel) {   /* one section, 2x */
        auto secs = panel->zoomSections();
        int k = std::atoi(z);
        if (k >= 0 && k < (int)secs.size()) {
            auto a = secs[(size_t)k].area.expanded(6.0f);
            img = img.getClippedImage((a * scale).toNearestInt());
        }
    }
    juce::File f(juce::File::getCurrentWorkingDirectory().getChildFile(out));
    f.deleteFile();
    juce::FileOutputStream os(f);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("wrote %s\n", out.toRawUTF8());
    return 0;
}
