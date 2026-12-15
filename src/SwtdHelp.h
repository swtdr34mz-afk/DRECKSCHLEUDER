/* SwtdHelp.h: tooltips and the ? button, the same in every swtdr34mz plugin.

   - swtd::Tips: a TooltipWindow over the editor. Hover over a control: its name in bold and one line on what it
     does (the line comes from the plugin's manual, TipsText.h, made by the manual tools). The plugin gives it a
     finder: for the component under the mouse (and the mouse there), the control's parameter and/or its printed
     label. Anything else with a JUCE tooltip (setTooltip) shows that.
   - swtd::ValueEntry: Cmd/Ctrl-click a control, type its value (Enter), Esc or a click elsewhere closes.
   - swtd::HelpButton: a small round "?" with: Open the manual (the homepage's /manuals/<slug>/), Tooltips on / off
     and, in a plugin with section zoom (help.withZoom()), Section zoom on / off. The switches are one setting for
     all the plugins (Documents/../swtdr34mz/help.settings); tooltips on, section zoom off by default (Tom, 7.12.). The editor asks
     swtd::HelpSettings::zoom() before it opens a zoomed section.

   Use (in the editor):   swtd::Tips tips { this, "aria", kTips };    (a member, after the panel; then in the
                          constructor tips.setFinder(...): the control under the mouse -> its parameter / label)
                          swtd::HelpButton help { "aria" };  addAndMakeVisible(help);  help.setBounds(...)
*/
#pragma once
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <functional>
#include <vector>

namespace swtd {

struct TipText { const char *key, *text; };   /* key: a printed label in capitals ("CUTOFF"), text: one short line */

struct HelpSettings {
    /* No static juce object here: a static PropertiesFile (a Timer, a file write in its destructor) lives until the
     * host unloads the plugin, and on Windows that runs under the loader lock - FL Studio hung on closing. The two
     * switches are read once into plain atomics; a change opens the file, writes it and closes it again at once. */
    static juce::PropertiesFile::Options options()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "help"; o.folderName = "swtdr34mz"; o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.millisecondsBeforeSaving = -1;   /* (no timer: written when asked) */
        return o;
    }
    static bool read(std::atomic<int> &c, const char *key, bool def)
    {
        int v = c.load();
        if (v < 0) {
            juce::PropertiesFile f(options());
            v = f.getBoolValue(key, def) ? 1 : 0;
            c.store(v);
        }
        return v != 0;
    }
    static void write(std::atomic<int> &c, const char *key, bool on)
    {
        c.store(on ? 1 : 0);
        juce::PropertiesFile f(options());
        f.setValue(key, on);
        f.saveIfNeeded();
    }
    static std::atomic<int> &tipsC() { static std::atomic<int> c{-1}; return c; }
    static std::atomic<int> &zoomC() { static std::atomic<int> c{-1}; return c; }
    static bool tips() { return read(tipsC(), "tooltips", true); }
    static void setTips(bool on) { write(tipsC(), "tooltips", on); }
    static bool zoom() { return read(zoomC(), "sectionzoom", false); }
    static void setZoom(bool on) { write(zoomC(), "sectionzoom", on); }
};

/* what a finder returns for the thing under the mouse: a parameter, a printed label, or both */
struct Found {
    juce::AudioProcessorParameter *param = nullptr;
    juce::String label;
};

class Tips : public juce::TooltipWindow
{
public:
    using Finder = std::function<Found(juce::Component &, juce::Point<int>)>;   /* (point: in that component) */

    template <size_t N>
    Tips(juce::Component *editor, Finder f, const char *slug, const TipText (&table)[N])
        : juce::TooltipWindow(editor, 650), finder(std::move(f)), tips(table), nTips((int)N)
    {
        juce::ignoreUnused(slug);
        setLookAndFeel(&look);
        setAlwaysOnTop(true);
    }
    template <size_t N>
    Tips(juce::Component *editor, const char *slug, const TipText (&table)[N]) : Tips(editor, Finder(), slug, table) {}
    ~Tips() override { setLookAndFeel(nullptr); }
    void setFinder(Finder f) { finder = std::move(f); }
    const Finder &getFinder() const { return finder; }

    /* Windows (Direct2D) in some hosts, e.g. Studio One: when the tip hides or moves, the panel behind it was not
       always drawn again, so old tip texts stayed on screen until a resize. Redraw that area ourselves. */
    void visibilityChanged() override { clearBehind(!isVisible()); }
    void moved() override { clearBehind(false); }
    void resized() override { clearBehind(false); }

    juce::String getTipFor(juce::Component &c) override
    {
        if (!HelpSettings::tips() || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) return {};
        if (finder) {
            auto pos = c.getMouseXYRelative();
            Found fd = finder(c, pos);
            if (fd.param != nullptr || fd.label.isNotEmpty()) {
                juce::String full = fd.param != nullptr ? fd.param->getName(64).trim() : juce::String();
                juce::String name = (fd.label.isNotEmpty() ? fd.label : full).replaceCharacters("\n", " ").trim();
                juce::String desc = describe(name);
                if (desc.isEmpty() && full.isNotEmpty()) desc = describe(full);
                if (desc.isEmpty()) desc = generic(name);
                if (desc.isEmpty() && full.isNotEmpty()) desc = generic(full);
                if (desc.isEmpty() && (name.length() <= 2 || name.containsOnly("0123456789 ."))) return {};   /* ("1": says nothing) */
                return name.toUpperCase() + (desc.isNotEmpty() ? "\n" + desc : juce::String());
            }
        }
        /* a control's own JUCE tooltip ("NAME: value"): with the manual's line for NAME */
        auto t = juce::TooltipWindow::getTipFor(c);
        if (t.isNotEmpty() && !t.containsChar('\n')) {
            auto nm = t.upToFirstOccurrenceOf(":", false, false).trim();
            auto d = describe(nm);
            if (d.isEmpty()) d = generic(nm);
            if (d.isNotEmpty()) t << "\n" << d;
        }
        return t;
    }

    /* a line for the controls every synth has, when the manual has none of its own (the last word decides) */
    static juce::String generic(const juce::String &label)
    {
        static const TipText g[] = {
            { "ATTACK", "How fast it fades in." }, { "DECAY", "How fast it falls after the start." },
            { "SUSTAIN", "The level while you hold the key." }, { "RELEASE", "How long it rings after you let go." },
            { "CUTOFF", "Bright or dark." }, { "FREQ", "The frequency: pitch, or speed." }, { "FREQUENCY", "The frequency: pitch, or speed." },
            { "RESONANCE", "The whistle at the cutoff." }, { "RESO", "The whistle at the cutoff." }, { "RES", "The whistle at the cutoff." },
            { "RATE", "Speed." }, { "SPEED", "Speed." }, { "AMOUNT", "How much." }, { "AMT", "How much." }, { "DEPTH", "How much." },
            { "LEVEL", "Loudness." }, { "VOLUME", "Loudness." }, { "PAN", "Left or right." }, { "MIX", "Dry or wet, or the balance." },
            { "WAVE", "The waveform." }, { "SHAPE", "The waveform's shape." }, { "DEST", "Where it goes." }, { "DESTINATION", "Where it goes." },
            { "SOURCE", "What moves it." }, { "GLIDE", "Notes slide into each other." }, { "PORTAMENTO", "Notes slide into each other." },
            { "DETUNE", "A little out of tune: wider, fatter." }, { "FINE", "Fine tuning." }, { "TUNE", "Tuning." }, { "COARSE", "Tuning in semitones." },
            { "OCTAVE", "Octave up or down." }, { "NOISE", "Hiss." }, { "SYNC", "Locks to the tempo, or to the other oscillator." },
            { "TRACK", "High notes brighter (keyboard tracking)." }, { "KB TRACK", "High notes brighter (keyboard tracking)." }, { "KEYTRACK", "High notes brighter (keyboard tracking)." },
            { "VELOCITY", "Play harder: more of it." }, { "VELO", "Play harder: more of it." }, { "DRIVE", "Dirt." },
            { "PW", "Pulse width: hollow to thin." }, { "PULSE WIDTH", "Pulse width: hollow to thin." }, { "FEEDBACK", "How often it repeats." },
            { "TIME", "Time." }, { "SWING", "Groove: every second step later." }, { "TEMPO", "Speed." }, { "BPM", "Speed." },
            { "SPREAD", "Wider in stereo." }, { "WIDTH", "Stereo width." }, { "GATE", "Note length." }, { "LENGTH", "How many steps." },
            { "DELAY", "Echo, or a wait before it starts." }, { "REVERB", "Room." }, { "CHORUS", "Wider, shimmering." },
            { "HOLD", "Notes keep playing." }, { "LATCH", "Notes keep playing after you let go." }, { "UNISON", "All voices on one note: fat." },
            { "SUB", "An octave below." }, { "RING", "Ring modulation: bells and metal." }, { "ENV", "Envelope amount." },
            { "ENV AMT", "How much the envelope moves it." }, { "MONO", "One note at a time." }, { "LOOP", "Repeats like an LFO." },
        };
        auto words = juce::StringArray::fromTokens(label.toUpperCase().replaceCharacters("_-/.:", "     "), " ", "");
        words.removeEmptyStrings();
        for (int k = juce::jmin(2, words.size()); k >= 1; --k) {
            juce::StringArray tail; for (int i = words.size() - k; i < words.size(); ++i) tail.add(words[i]);
            auto key = tail.joinIntoString(" ");
            for (auto &t : g) if (key == t.key) return t.text;
        }
        return {};
    }

    /* the manual's line for a label: the whole label, then its words from the end ("FILTER CUTOFF": "CUTOFF") */
    juce::String describe(juce::String label) const
    {
        auto norm = [](juce::String s) {
            s = s.toUpperCase().replaceCharacters("_-/.:", "     ");
            return s.retainCharacters("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 +>&").trim().replace("  ", " ");
        };
        juce::String n = norm(label);
        auto find = [&](const juce::String &k) -> juce::String {
            for (int i = 0; i < nTips; ++i) if (k == tips[i].key) return juce::String::fromUTF8(tips[i].text);
            return {};
        };
        if (auto t = find(n); t.isNotEmpty()) return t;
        auto words = juce::StringArray::fromTokens(n, " ", "");
        for (int start = 1; start < words.size(); ++start) {           /* drop words from the front */
            juce::StringArray rest; for (int i = start; i < words.size(); ++i) rest.add(words[i]);
            if (auto t = find(rest.joinIntoString(" ")); t.isNotEmpty()) return t;
        }
        for (int end = words.size() - 1; end > 0; --end) {             /* or a number at the back ("CUTOFF 1") */
            if (words[end].length() > 2 && !words[end].containsOnly("0123456789")) break;
            juce::StringArray head; for (int i = 0; i < end; ++i) head.add(words[i]);
            if (auto t = find(head.joinIntoString(" ")); t.isNotEmpty()) return t;
        }
        return {};
    }

private:
    struct Look : juce::LookAndFeel_V4 {
        static juce::Font nameFont() { return juce::Font(juce::FontOptions(15.0f, juce::Font::bold)).withExtraKerningFactor(0.04f); }
        static juce::Font textFont() { return juce::Font(juce::FontOptions(13.5f)); }
        static constexpr int W = 270, P = 10;
        juce::Rectangle<int> getTooltipBounds(const juce::String &tip, juce::Point<int> pos, juce::Rectangle<int> area) override
        {
            auto lines = juce::StringArray::fromLines(tip);
            float w = 0;
            juce::AttributedString as = text(tip);
            juce::TextLayout tl; tl.createLayout(as, (float)(W - 2 * P));
            for (int i = 0; i < tl.getNumLines(); ++i) w = juce::jmax(w, tl.getLine(i).getLineBoundsX().getLength());
            int ww = juce::jmin(W, (int)std::ceil(w) + 2 * P + 2), hh = (int)std::ceil(tl.getHeight()) + 2 * P - 2;
            int x = pos.x + 14, y = pos.y + 20;
            if (x + ww > area.getRight()) x = pos.x - ww - 6;
            if (y + hh > area.getBottom()) y = pos.y - hh - 8;
            return juce::Rectangle<int>(x, y, ww, hh).constrainedWithin(area);
        }
        void drawTooltip(juce::Graphics &g, const juce::String &tip, int w, int h) override
        {
            auto r = juce::Rectangle<float>(0, 0, (float)w, (float)h).reduced(0.5f);
            g.setColour(juce::Colour(0xf20b1012)); g.fillRoundedRectangle(r, 7.0f);
            g.setColour(juce::Colour(0xff00f6ff).withAlpha(0.85f)); g.drawRoundedRectangle(r, 7.0f, 1.2f);
            juce::TextLayout tl; tl.createLayout(text(tip), (float)(W - 2 * P));
            tl.draw(g, juce::Rectangle<float>((float)P, (float)P - 2.0f, (float)(w - 2 * P), (float)(h - 2 * P + 2)));
        }
        static juce::AttributedString text(const juce::String &tip)
        {
            juce::AttributedString as;
            auto lines = juce::StringArray::fromLines(tip);
            as.append(lines[0], nameFont(), juce::Colour(0xff00f6ff));
            if (lines.size() > 1) {
                lines.remove(0);
                as.append("\n" + lines.joinIntoString(" "), textFont(), juce::Colour(0xffe6fbfc));
            }
            as.setWordWrap(juce::AttributedString::byWord);
            as.setLineSpacing(2.0f);
            return as;
        }
    } look;

    Finder finder;
    juce::Rectangle<int> shownAt;                 /* where the tip was last drawn (in the editor) */
    void clearBehind(bool hidden)
    {
        if (auto *p = getParentComponent()) {
            if (hidden) p->repaint();             /* once per tip: the whole editor, so nothing stays behind */
            else if (!shownAt.isEmpty()) p->repaint(shownAt.expanded(6));
        }
        shownAt = isVisible() ? getBoundsInParent() : juce::Rectangle<int>();
    }
    const TipText *tips;
    int nTips;
};

/* ------------------------------------------------------------------------------------------------ the offline manual --- */
/* The manual inside the plugin, no internet needed: the "?" -> "Manual". Its text is the homepage manual without pictures,
   made by tools/manuals/mantext.py into the plugin's src/ManualText.h (kManual). Shown over the editor like a sheet of
   smoked glass; X, ESC or a click beside it closes it. */
struct ManLine { char kind; const char *a, *b; };   /* 'H' chapter, 'S' sub-heading, 'P' paragraph, 'R' term + text */

class ManualView : public juce::Component
{
public:
    ManualView(const ManLine *lines, juce::String name) : man(lines), title(std::move(name))
    {
        setWantsKeyboardFocus(true);
        text.setMultiLine(true, true); text.setReadOnly(true); text.setCaretVisible(false);
        text.setScrollbarsShown(true); text.setPopupMenuEnabled(true);
        text.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
        text.setColour(juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
        text.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
        text.setColour(juce::TextEditor::highlightColourId, juce::Colour(0x5500f6ff));
        text.onEscapeKey = [this] { close(); };
        addAndMakeVisible(text);
        setTitle("Manual"); setDescription(title + " manual");
    }
    /* open it over the editor that holds `from` (the "?") */
    static void show(juce::Component &from, const ManLine *lines, const juce::String &name)
    {
        juce::Component *ed = from.findParentComponentOfClass<juce::AudioProcessorEditor>();
        if (ed == nullptr) ed = from.getParentComponent();
        if (ed == nullptr || lines == nullptr) return;
        for (auto *c : ed->getChildren()) if (dynamic_cast<ManualView *>(c) != nullptr) { c->toFront(true); return; }
        auto *v = new ManualView(lines, name);
        ed->addAndMakeVisible(v);
        v->setBounds(ed->getLocalBounds());
        v->toFront(true); v->grabKeyboardFocus();
    }
    void resized() override
    {
        auto c = card();
        float u = c.getWidth() / 60.0f;   /* everything scales with the window */
        text.setBounds(c.reduced(u * 1.6f).withTrimmedTop(u * 4.2f).toNearestInt());
        fill(juce::jlimit(13.0f, 24.0f, c.getHeight() / 36.0f));   /* ~17 px at the standard size: easy to read */
    }
    void paint(juce::Graphics &g) override
    {
        g.fillAll(juce::Colour(0xb0000000));
        auto c = card(); float u = c.getWidth() / 60.0f, rr = u * 0.9f;
        g.setColour(juce::Colour(0xf20b1114)); g.fillRoundedRectangle(c, rr);
        /* smoked glass: a soft, wide sheen from the top left, no hard edge */
        juce::ColourGradient sh(juce::Colours::white.withAlpha(0.07f), c.getX(), c.getY(),
                                juce::Colours::transparentWhite, c.getX() + c.getWidth() * 0.55f, c.getY() + c.getHeight() * 0.5f, false);
        g.setGradientFill(sh); g.fillRoundedRectangle(c, rr);
        g.setColour(juce::Colour(0xff00f6ff).withAlpha(0.45f)); g.drawRoundedRectangle(c.reduced(0.5f), rr, 1.2f);
        auto head = c.reduced(u * 1.6f).removeFromTop(u * 3.2f);
        g.setColour(juce::Colour(0xff00f6ff));
        g.setFont(juce::Font(juce::FontOptions(juce::jlimit(16.0f, 34.0f, c.getHeight() / 26.0f), juce::Font::bold)));
        g.drawText(title + "  -  MANUAL", head, juce::Justification::centredLeft);
        g.setColour(juce::Colour(0xff00f6ff).withAlpha(0.25f));
        g.fillRect(head.getX(), head.getBottom() + u * 0.3f, head.getWidth(), 1.0f);
        auto x = closeBox();
        g.setColour(juce::Colour(0xff00f6ff).withAlpha(overX ? 1.0f : 0.7f));
        float k = x.getWidth() * 0.3f;
        g.drawLine(x.getX() + k, x.getY() + k, x.getRight() - k, x.getBottom() - k, 2.0f);
        g.drawLine(x.getRight() - k, x.getY() + k, x.getX() + k, x.getBottom() - k, 2.0f);
    }
    void mouseMove(const juce::MouseEvent &e) override { bool o = closeBox().contains(e.position); if (o != overX) { overX = o; repaint(); } }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (closeBox().contains(e.position) || !card().contains(e.position)) close();
    }
    bool keyPressed(const juce::KeyPress &k) override
    {
        if (k == juce::KeyPress::escapeKey) { close(); return true; }
        return false;
    }
private:
    juce::Rectangle<float> card() const
    {
        auto b = getLocalBounds().toFloat();
        float w = juce::jmin(b.getWidth() * 0.86f, b.getHeight() * 1.15f), h = b.getHeight() * 0.9f;
        return b.withSizeKeepingCentre(w, h);
    }
    juce::Rectangle<float> closeBox() const
    {
        auto c = card(); float u = c.getWidth() / 60.0f, s = u * 2.4f;
        return { c.getRight() - u * 1.2f - s, c.getY() + u * 1.6f + (u * 3.2f - s) * 0.5f, s, s };
    }
    void fill(float fs)
    {
        if (std::abs(fs - filled) < 0.5f) return;
        filled = fs;
        auto *view = scroller();   /* (keeps the place read when the text is laid out again) */
        auto pos = view ? view->getViewPositionY() : 0;
        text.clear();
        const juce::Colour hc(0xff00f6ff), tc(0xffd9e4e8), dc(0xffa9bcc4);
        auto put = [&](const juce::String &s, float size, bool bold, juce::Colour col) {
            text.setFont(juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)));
            text.setColour(juce::TextEditor::textColourId, col);
            text.insertTextAtCaret(s);
        };
        bool first = true;
        for (auto *l = man; l->a != nullptr; ++l) {
            juce::String a = juce::String::fromUTF8(l->a), b = juce::String::fromUTF8(l->b);
            switch (l->kind) {
                case 'H': put(juce::String(first ? "" : "\n") + a.toUpperCase() + "\n", fs * 1.35f, true, hc); break;
                case 'S': put("\n" + a + "\n", fs * 1.1f, true, tc); break;
                case 'R': put(a + "   ", fs, true, tc); put(b + "\n", fs, false, dc); put("\n", fs * 0.35f, false, dc); break;
                default:  put(a + "\n", fs, false, dc); break;
            }
            first = false;
        }
        text.moveCaretToTop(false);
        if (view) view->setViewPosition(0, pos);
    }
    /* the TextEditor's own Viewport, found among its children: TextEditor::getViewport() is not in every JUCE
       version these plugins build with */
    juce::Viewport *scroller()
    {
        for (auto *ch : text.getChildren())
            if (auto *vp = dynamic_cast<juce::Viewport *>(ch)) return vp;
        return nullptr;
    }
    void close()
    {
        juce::Component::SafePointer<ManualView> self(this);
        juce::MessageManager::callAsync([self] { if (self != nullptr) delete self.getComponent(); });
    }
    const ManLine *man;
    juce::String title;
    juce::TextEditor text;
    float filled = 0.0f;
    bool overX = false;
};

/* the round "?": Open the manual, Tooltips on / off, Section zoom on / off (withZoom).
   Its place is the same in every plugin: right beside the PHONE button (placeBesidePhone), or - a plugin without
   PHONE - in the window's top right corner (placeCorner). onChange: called after a switch was flipped (a plugin with
   section zoom shows or hides its sections' tabs there). */
/* ------------------------------------------------------------------------------------------------ the Ko-fi button --- */
/* A small round button beside the "?" (HelpButton puts it there by itself): the coffee cup of the homepage in Ko-fi
   amber, a click opens ko-fi.com/swtdr34mz. Same size and ring as the "?". */
class KofiButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr const char *url = "https://ko-fi.com/swtdr34mz";
    KofiButton()
    {
        setTooltip("KO-FI\nEverything stays free. A coffee helps keep it going.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTitle("Ko-fi"); setDescription("Buy me a coffee on Ko-fi (opens the browser)");
        setWantsKeyboardFocus(false);
    }
    void paint(juce::Graphics &g) override
    {
        const juce::Colour amber(0xffffb627);
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        float d = juce::jmin(r.getWidth(), r.getHeight());
        auto c = r.withSizeKeepingCentre(d, d);
        if (over) { g.setColour(amber.withAlpha(0.22f)); g.fillEllipse(c.expanded(0.5f)); }
        g.setColour(juce::Colour(0xff0b1012).withAlpha(over ? 1.0f : 0.85f)); g.fillEllipse(c.reduced(over ? 1.0f : 0.0f));
        g.setColour(amber.withAlpha(over ? 1.0f : 0.8f)); g.drawEllipse(c.reduced(0.6f), 1.2f);
        /* the homepage's cup (viewBox 16 x 14), centred, about half the button wide */
        const float w = d * 0.52f, h = w * 14.0f / 16.0f;
        auto box = c.withSizeKeepingCentre(w, h).translated(d * 0.02f, d * 0.02f);
        auto tf = juce::AffineTransform::scale(w / 16.0f, h / 14.0f).translated(box.getX(), box.getY());
        juce::Path cup;
        cup.startNewSubPath(1, 3); cup.lineTo(12, 3); cup.lineTo(12, 8);
        cup.quadraticTo(12, 12, 8, 12); cup.lineTo(5, 12); cup.quadraticTo(1, 12, 1, 8); cup.closeSubPath();
        juce::Path handle;
        handle.startNewSubPath(12, 4.5f); handle.lineTo(13.2f, 4.5f);
        handle.quadraticTo(15.0f, 4.5f, 15.0f, 6.3f); handle.quadraticTo(15.0f, 8.1f, 13.2f, 8.1f); handle.lineTo(12, 8.1f);
        juce::Path heart;
        heart.startNewSubPath(6.5f, 9.6f); heart.lineTo(4.6f, 7.8f);
        heart.quadraticTo(4.0f, 6.6f, 5.4f, 6.3f); heart.quadraticTo(6.2f, 6.2f, 6.5f, 6.9f);
        heart.quadraticTo(6.8f, 6.2f, 7.6f, 6.3f); heart.quadraticTo(9.0f, 6.6f, 8.4f, 7.8f); heart.closeSubPath();
        g.setColour(amber.withAlpha(over ? 1.0f : 0.9f));
        g.fillPath(cup, tf);
        g.strokePath(handle, juce::PathStrokeType(1.6f * w / 16.0f), tf);
        g.setColour(juce::Colour(0xff0b1012));
        g.fillPath(heart, tf);
    }
    void mouseEnter(const juce::MouseEvent &) override { over = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { over = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (getLocalBounds().contains(e.getPosition()) && !e.mods.isPopupMenu()) juce::URL(url).launchInDefaultBrowser();
    }
private:
    bool over = false;
};

class HelpButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    HelpButton &withZoom(bool has = true) { zoomItem = has; return *this; }   /* the plugin has section zoom */
    /* the Ko-fi button's own place (centre, same fractions as place()) where beside the "?" would touch the panel;
       side = -1: always left of the "?", +1: always right, 0: right if there is room */
    HelpButton &kofiAt(float cx, float cy) { kofiCx = cx; kofiCy = cy; return *this; }
    HelpButton &kofiSide(int side) { kofiDir = side; return *this; }
    /* or relative to the "?": its centre moved by (dx, dy) diameters of the "?" (scales and skins along with it) */
    HelpButton &kofiNear(float dx, float dy) { kofiDx = dx; kofiDy = dy; kofiRel = true; return *this; }
    /* the built-in manual (src/ManualText.h's kManual, mantext.py): "Manual" opens it in the plugin, offline */
    HelpButton &withManual(const ManLine *lines, juce::String name) { man = lines; manName = std::move(name); return *this; }
    std::function<void()> onChange;
    explicit HelpButton(juce::String manualSlug) : slug(std::move(manualSlug))
    {
        setTooltip("HELP\nThe manual, and tooltips on / off.");
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        setTitle("Help"); setDescription("The manual, and tooltips on or off");
    }
    /* its place in the editor: centre at (cx, cy) and diameter d, as fractions of the editor's width and height
       (d of the width), so it scales with the window; cy < 0: -cy of the width (a window whose height changes) */
    void place(float cx, float cy, float d)
    {
        if (auto *p = getParentComponent()) {
            float W = (float)p->getWidth(), H = (float)p->getHeight(), s = juce::jmax(16.0f, d * W);
            setBounds(juce::Rectangle<float>(s, s).withCentre({ cx * W, cy < 0.0f ? -cy * W : cy * H }).toNearestInt());
            toFront(false);
            /* the Ko-fi button beside it: to the right if there is room, else to the left */
            if (kofi.getParentComponent() != p) p->addAndMakeVisible(kofi);
            const int gap = juce::jmax(4, (int)std::lround(s * 0.3f));
            auto k = getBounds().translated(getWidth() + gap, 0);
            if (kofiDir < 0 || (kofiDir == 0 && k.getRight() > p->getWidth() - 2)) k = getBounds().translated(-(getWidth() + gap), 0);
            if (kofiRel) k = getBounds().translated((int)std::lround(kofiDx * s), (int)std::lround(kofiDy * s));
            if (kofiCx >= 0.0f) k = getBounds().withCentre(juce::Point<float>(kofiCx * W, kofiCy < 0.0f ? -kofiCy * W : kofiCy * H).toInt());
            kofi.setBounds(k);
            kofi.setVisible(isVisible());
            kofi.toFront(false);
        }
    }
    /* the standard place: right beside the PHONE button, as tall as it; phone: its bounds in the panel's own
       coordinates, panelW x panelH: the panel's size (the editor shows the panel scaled to its width) */
    void placeBesidePhone(juce::Rectangle<float> phone, float panelW, float panelH)
    {
        float d = phone.getHeight(), gap = juce::jmax(6.0f, d * 0.3f);
        place((phone.getRight() + gap + d * 0.5f) / panelW, phone.getCentreY() / panelH, d / panelW);
    }
    /* a plugin without PHONE: the top right corner */
    void placeCorner() { place(0.982f, -0.018f, 0.022f); }
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat().reduced(1.0f);
        float d = juce::jmin(r.getWidth(), r.getHeight());
        auto c = r.withSizeKeepingCentre(d, d);
        g.setColour(juce::Colour(0xff0b1012).withAlpha(over ? 1.0f : 0.85f)); g.fillEllipse(c);
        g.setColour(juce::Colour(0xff00f6ff).withAlpha(over ? 1.0f : 0.75f)); g.drawEllipse(c.reduced(0.6f), 1.2f);
        g.setFont(juce::Font(juce::FontOptions(d * 0.68f, juce::Font::bold)));
        g.drawText("?", c.translated(0.0f, -0.3f), juce::Justification::centred);
    }
    void mouseEnter(const juce::MouseEvent &) override { over = true; repaint(); }
    void mouseExit(const juce::MouseEvent &) override { over = false; repaint(); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!getLocalBounds().contains(e.getPosition())) return;
        juce::PopupMenu m;
        if (man != nullptr) { m.addItem(4, "Manual"); m.addItem(1, "Manual online (with pictures)"); }
        else m.addItem(1, "Open the manual");
        m.addItem(2, "Tooltips", true, HelpSettings::tips());
        m.addSeparator();
        m.addItem(5, "Support me on Ko-fi");
        if (zoomItem) m.addItem(3, "Section zoom", true, HelpSettings::zoom());
        juce::String s = slug;
        juce::Component::SafePointer<HelpButton> self(this);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [s, self](int r) {
            if (r == 1) juce::URL("https://swtdr34mz-afk.github.io/manuals/" + s + "/").launchInDefaultBrowser();
            if (r == 4 && self != nullptr) ManualView::show(*self, self->man, self->manName);
            if (r == 2) HelpSettings::setTips(!HelpSettings::tips());
            if (r == 5) juce::URL(KofiButton::url).launchInDefaultBrowser();
            if (r == 3) HelpSettings::setZoom(!HelpSettings::zoom());
            if ((r == 2 || r == 3) && self != nullptr && self->onChange) self->onChange();
        });
    }
    void visibilityChanged() override { kofi.setVisible(isVisible()); }
    KofiButton &kofiButton() { return kofi; }
private:
    KofiButton kofi;
    float kofiCx = -1.0f, kofiCy = 0.0f;
    int kofiDir = 0;
    float kofiDx = 0.0f, kofiDy = 0.0f;
    bool kofiRel = false;
    juce::String slug, manName;
    const ManLine *man = nullptr;
    bool over = false, zoomItem = false;
};

/* ------------------------------------------------------------------------------------------------ fitToScreen --- */
/* A plugin window never opens larger than the screen it is on: at most ~86 % of its width and ~78 % of its height
 * (room for the DAW's window frame and title bar, so the resize corner stays reachable). Called at the end of the
 * editor's constructor; it shrinks the window, keeping its proportions, only when it would not fit - whether it is a
 * fresh install (no size kept yet) or a size kept from a bigger screen. Checked again once the window is on screen,
 * on the display it actually opened on, and whenever the host changes its HiDPI scale (Cubase on Windows draws the
 * editor 1.5 or 2 times larger): the scaled window has to fit, and the largest size the corner can drag to with it. */
inline void fitToScreen(juce::Component &ed)
{
    if (std::getenv("SWTD_NO_FIT") != nullptr) return;   /* headless size tests */
    struct Fit : juce::ComponentListener
    {
        bool busy = false;
        static const juce::Displays::Display *display(juce::Component &c)
        {
            auto &ds = juce::Desktop::getInstance().getDisplays();
            const juce::Displays::Display *d = c.isShowing() ? ds.getDisplayForRect(c.getScreenBounds())
                                                             : ds.getDisplayForPoint(juce::Desktop::getMousePosition());
            return d != nullptr ? d : ds.getPrimaryDisplay();
        }
        static void apply(juce::Component &c, const juce::Displays::Display *d)
        {
            if (d == nullptr || c.getWidth() <= 0 || c.getHeight() <= 0)
                return;
            const auto a = d->userArea;
            const double maxW = a.getWidth() - 16.0, maxH = a.getHeight() - 64.0;   /* only when it truly does not fit */
            /* the host's scale against the screen's own: in step they cancel out; out of step (a host scaling on
               top of Windows) the window is that much larger on screen */
            const double hs = juce::jmax(0.25, (double)c.getTransform().getScaleFactor());
            const double eff = juce::jmax(1.0, hs / juce::jmax(0.25, d->scale > 0.0 ? d->scale : 1.0));
            if (auto *e = dynamic_cast<juce::AudioProcessorEditor *>(&c))
                if (auto *k = e->getConstrainer(); k != nullptr && eff > 1.0)
                    k->setMaximumSize(juce::jmax(k->getMinimumWidth(), juce::jmin(k->getMaximumWidth(), (int)(maxW / eff))),
                                      juce::jmax(k->getMinimumHeight(), juce::jmin(k->getMaximumHeight(), (int)(maxH / eff))));
            const double k = juce::jmin(1.0, maxW / (c.getWidth() * eff), maxH / (c.getHeight() * eff));
            if (k < 0.999)
                c.setSize(juce::jmax(1, (int)std::floor(c.getWidth() * k)), juce::jmax(1, (int)std::floor(c.getHeight() * k)));
        }
        void componentMovedOrResized(juce::Component &c, bool, bool) override
        {
            if (busy) return;
            busy = true;
            apply(c, display(c));
            busy = false;
        }
        void componentBeingDeleted(juce::Component &c) override
        {
            c.removeComponentListener(this);
            delete this;
        }
    };
    Fit::apply(ed, Fit::display(ed));
    ed.addComponentListener(new Fit());   /* (a new HiDPI scale moves the editor's transform: it refits) */
    juce::Component::SafePointer<juce::Component> sp(&ed);
    for (int ms : {300, 1500})   /* (and again later: some hosts set the HiDPI scale only after the window shows) */
        juce::Timer::callAfterDelay(ms, [sp] {
            if (sp != nullptr && sp->isShowing())
                Fit::apply(*sp, Fit::display(*sp));
        });
}

/* ParamWatch: knobs moved outside the window - a hardware controller (MIDI learn), host automation - show up
 * in the plugin's display like a knob turned with the mouse. Call poll() from the editor's timer; it returns
 * the index (in getParameters() order) of the parameter that moved by itself since the last call, else -1.
 * Many at once is a patch change and gives -1. A move made in the window gives the same index again: harmless. */
struct ParamWatch
{
    std::vector<float> seen;
    int poll(juce::AudioProcessor &p, int maxAtOnce = 3)
    {
        auto &ps = p.getParameters();
        if (seen.size() != (size_t)ps.size()) {
            seen.resize((size_t)ps.size());
            for (int i = 0; i < ps.size(); i++) seen[(size_t)i] = ps[i]->getValue();
            return -1;
        }
        int moved = -1, count = 0;
        for (int i = 0; i < ps.size(); i++) {
            float v = ps[i]->getValue();
            if (v != seen[(size_t)i]) { seen[(size_t)i] = v; moved = i; count++; }
        }
        return count >= 1 && count <= maxAtOnce ? moved : -1;
    }
};

/* Typing a value: Cmd-click (Ctrl-click on Windows and Linux) a control - a small box opens with its value. Type a
   number (units as the control shows them: k, Hz, ms, s, %, dB ...) or, for a switch, a choice's name or its number;
   Enter sets it, Esc or a click anywhere else closes the box and changes nothing. The control is found with the
   tooltips' finder, so whatever shows a tooltip with its parameter can be typed into.
   Use (in the editor, a member after tips):   swtd::ValueEntry values { this, tips }; */
class ValueEntry : private juce::MouseListener
{
public:
    ValueEntry(juce::Component *ed, Tips &t) : editor(ed), tips(t)
    {
        box.setJustification(juce::Justification::centred);
        box.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold)));
        box.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xf0101113));
        box.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff3a3c42));
        box.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xff8fd3ff));
        box.setColour(juce::TextEditor::textColourId, juce::Colour(0xffe9eef5));
        box.setColour(juce::TextEditor::highlightColourId, juce::Colour(0xff2f6f99));
        box.onReturnKey = [this] { apply(); };
        box.onEscapeKey = [this] { close(); };
        box.onFocusLost = [this] { close(); };
        juce::Desktop::getInstance().addGlobalMouseListener(this);
    }
    ~ValueEntry() override { juce::Desktop::getInstance().removeGlobalMouseListener(this); }

    /* the number in a text, in its base unit (k x1000, ms x0.001); hasUnit: it said k, ms, s or Hz */
    static bool readNumber(const juce::String &text, double &x, bool *hasUnit = nullptr)
    {
        auto s = text.toLowerCase().replaceCharacter(',', '.');
        int n = s.length(), i = 0;
        auto dig = [](juce::juce_wchar c) { return c >= '0' && c <= '9'; };
        while (i < n && !(dig(s[i]) || ((s[i] == '-' || s[i] == '+' || s[i] == '.') && i + 1 < n && (dig(s[i + 1]) || s[i + 1] == '.'))))
            i++;
        if (i >= n) return false;
        int j = i + 1;
        while (j < n && (dig(s[j]) || s[j] == '.')) j++;
        x = s.substring(i, j).getDoubleValue();
        auto u = s.substring(j).trimStart();
        bool unit = true;
        if (u.startsWith("ms")) x *= 0.001;
        else if (u.startsWith("k")) x *= 1000.0;
        else if (u.startsWith("s") || u.startsWith("hz")) {}
        else unit = false;
        if (hasUnit) *hasUnit = unit;
        return true;
    }
    /* a note as typed or shown: "C3", "F#2", "Bb1", "A2 +12" (cents after it) - in semitones (C0 = 0); the same
       reading on both sides, so the plugin's own octave numbering is kept */
    static bool readNote(const juce::String &text, double &semis)
    {
        auto s = text.trim().toUpperCase();
        if (s.isEmpty()) return false;
        static const int base[7] = {9, 11, 0, 2, 4, 5, 7};   /* A B C D E F G */
        auto c = s[0];
        if (c < 'A' || c > 'G') return false;
        int n = base[c - 'A'], i = 1;
        if (i < s.length() && s[i] == '#') { n++; i++; }
        else if (i < s.length() && s[i] == 'B' && i + 1 < s.length() && (s[i + 1] == '-' || (s[i + 1] >= '0' && s[i + 1] <= '9'))) { n--; i++; }
        int j = i;
        if (j < s.length() && s[j] == '-') j++;
        if (j >= s.length() || s[j] < '0' || s[j] > '9') return false;
        while (j < s.length() && s[j] >= '0' && s[j] <= '9') j++;
        int oct = s.substring(i, j).getIntValue();
        double cents = 0.0;
        auto rest = s.substring(j).trim();
        if (rest.isNotEmpty()) {
            if (!(rest[0] == '+' || rest[0] == '-' || (rest[0] >= '0' && rest[0] <= '9'))) return false;
            cents = rest.retainCharacters("+-0123456789.").getDoubleValue();
        }
        semis = oct * 12.0 + n + cents / 100.0;
        return true;
    }
    /* the parameter's 0..1 value for what was typed */
    static bool parse(juce::AudioProcessorParameter &p, const juce::String &typed, float &out)
    {
        auto t = typed.trim();
        if (t.isEmpty()) return false;
        double wantNote, shownNote;
        if (readNote(t, wantNote) && readNote(p.getText(0.5f, 64), shownNote)) {   /* a control shown as notes */
            const int N = 7201;
            double best = 1e300;
            for (int k = 0; k < N; k++) {
                float v = (float)k / (float)(N - 1);
                double d;
                if (!readNote(p.getText(v, 64), d)) continue;
                double e = std::abs(d - wantNote);
                if (e < best) { best = e; out = v; }
            }
            if (best < 1e299) return true;
        }
        int steps = p.getNumSteps();
        if (steps >= 2 && steps <= 512) {
            bool numeric = false;
            for (int k = 0; k < steps; k++) {
                float v = (float)k / (float)(steps - 1);
                auto name = p.getText(v, 64).trim();
                if (name.equalsIgnoreCase(t)) { out = v; return true; }
                double d;
                numeric |= readNumber(name, d);
            }
            for (int k = 0; k < steps; k++) {
                float v = (float)k / (float)(steps - 1);
                if (p.getText(v, 64).trim().startsWithIgnoreCase(t)) { out = v; return true; }
            }
            if (!numeric) {                                   /* names only: a number picks the n-th */
                int k = t.getIntValue();
                if (t.containsOnly("0123456789") && k >= 1 && k <= steps) { out = (float)(k - 1) / (float)(steps - 1); return true; }
                return false;
            }
        }
        double want;
        bool wantUnit = false;
        if (!readNumber(t, want, &wantUnit)) return false;
        const int N = steps >= 2 && steps <= 512 ? steps : 2001;
        double best = 1e300;
        for (int k = 0; k < N; k++) {
            float v = (float)k / (float)(N - 1);
            auto shown = p.getText(v, 64);
            double d;
            if (!readNumber(shown, d)) continue;
            double e = std::abs(d - want) / (std::abs(want) + 1e-9);
            if (!wantUnit) {                                  /* "1.2" for "1.20 kHz": the number as it is shown, too */
                double raw = shown.toLowerCase().replaceCharacter(',', '.').retainCharacters("0123456789.-").getDoubleValue();
                e = std::min(e, std::abs(raw - want) / (std::abs(want) + 1e-9));
            }
            if (e < best) { best = e; out = v; }
        }
        return best < 1e299;
    }

private:
    juce::Component *editor;
    Tips &tips;
    juce::TextEditor box;
    juce::AudioProcessorParameter *param = nullptr;
    juce::uint32 openedAt = 0;

    bool inEditor(juce::Component *c) const { return c != nullptr && editor != nullptr && (c == editor || editor->isParentOf(c)); }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (box.isVisible() && e.eventComponent != &box && !box.isParentOf(e.eventComponent)
            && juce::Time::getMillisecondCounter() - openedAt > 250)
            close();
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        auto *c = e.eventComponent;
        if (!e.mods.isCommandDown() || e.mods.isPopupMenu() || !e.mouseWasClicked() || !inEditor(c) || c == &box || box.isParentOf(c))
            return;
        auto &f = tips.getFinder();
        if (!f) return;
        Found fd = f(*c, e.getPosition());
        if (fd.param != nullptr) open(*c, fd.param);
    }
    void open(juce::Component &c, juce::AudioProcessorParameter *p)
    {
        param = p;
        if (box.getParentComponent() != editor) editor->addChildComponent(box);
        auto r = editor->getLocalArea(&c, c.getLocalBounds());
        int w = juce::jlimit(150, 260, r.getWidth() + 60);
        box.setBounds(juce::Rectangle<int>(r.getCentreX() - w / 2, r.getCentreY() - 18, w, 36).constrainedWithin(editor->getLocalBounds()));
        box.setText(p->getCurrentValueAsText(), false);
        openedAt = juce::Time::getMillisecondCounter();
        box.setVisible(true);
        box.toFront(true);
        box.grabKeyboardFocus();
        box.selectAll();
    }
    void apply()
    {
        float v;
        if (param != nullptr && parse(*param, box.getText(), v)) {
            param->beginChangeGesture();
            param->setValueNotifyingHost(v);
            param->endChangeGesture();
            close();
        } else
            box.selectAll();                                  /* (not understood: try again) */
    }
    void close()
    {
        box.setVisible(false);
        param = nullptr;
    }
};

} // namespace swtd
