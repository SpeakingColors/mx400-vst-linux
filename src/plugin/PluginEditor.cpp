#include "PluginEditor.h"
#include "Studio87Link.h"
#include <catui/SodaPop.h>
#include <cmath>

using namespace juce;
using namespace mx400;

namespace mxui
{
// All text goes through here, so one number sets how big it is (read from a couch, too).
static FontOptions textFont (float size, int style = Font::plain) { return FontOptions (size * 1.13f, style); }
static FontOptions textFont (const String& name, float size, int style) { return FontOptions (name, size * 1.10f, style); }

// ---- look: Neon Navy (the FX plugin look), PurrOne wood cheeks --------------------------------
namespace C
{
    static Colour page()     { return Colour (0xff161638); }
    static Colour panel()    { return Colour (0xff2C2C62); }
    static Colour panelDark(){ return Colour (0xff1c1c4a); }
    static Colour graph()    { return Colour (0xff05060d); }
    static Colour line()     { return Colour (0xff33403f); }
    static Colour text()     { return Colour (0xffe8e6e1); }
    static Colour muted()    { return Colour (0xff9a9690); }
    static Colour title()    { return Colour (0xffE1CBF4); }
    static Colour amber()    { return catui::SodaPop::amber(); }
    static Colour mint()     { return catui::SodaPop::mint(); }
    static Colour sky()      { return catui::SodaPop::popSky(); }
    static Colour on()       { return Colour (0xff5b7fe8); }
}

struct Look : catui::CatLookAndFeel
{
    Look()
    {
        setColour (ResizableWindow::backgroundColourId, C::page());
        setColour (Label::textColourId, C::text());
        setColour (TextButton::buttonColourId, C::panelDark());
        setColour (TextButton::buttonOnColourId, C::on());
        setColour (TextButton::textColourOffId, C::text());
        setColour (TextButton::textColourOnId, Colours::white);
        setColour (ComboBox::backgroundColourId, C::panelDark());
        setColour (ComboBox::textColourId, C::text());
        setColour (ComboBox::outlineColourId, Colour (0xff4a4f8a));
        setColour (ComboBox::arrowColourId, C::title());
        setColour (PopupMenu::backgroundColourId, Colour (0xff1c1c4a));
        setColour (PopupMenu::textColourId, C::text());
        setColour (PopupMenu::highlightedBackgroundColourId, C::on());
        setColour (TextEditor::backgroundColourId, C::graph());
        setColour (TextEditor::textColourId, C::text());
        setColour (TextEditor::outlineColourId, Colour (0xff4a4f8a));
        setColour (ListBox::backgroundColourId, C::graph());
        setColour (TooltipWindow::backgroundColourId, Colour (0xff0e0e26));
        setColour (TooltipWindow::textColourId, C::text());
        setColour (TooltipWindow::outlineColourId, C::amber());
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider&) override
    {
        auto r = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (d, d);
        const float angle = a0 + pos * (a1 - a0);
        g.setColour (Colour (0xff0b0b20)); g.fillEllipse (r.expanded (2.0f));
        ColourGradient cg (Colour (0xff3a3a52), r.getX(), r.getY(), Colour (0xff0e0e18), r.getRight(), r.getBottom(), false);
        g.setGradientFill (cg); g.fillEllipse (r);
        Path arc; arc.addCentredArc (r.getCentreX(), r.getCentreY(), d * 0.5f + 1.0f, d * 0.5f + 1.0f, 0.0f, a0, angle, true);
        g.setColour (C::amber()); g.strokePath (arc, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        Path tick; tick.addRoundedRectangle (-1.5f, -d * 0.5f + 3.0f, 3.0f, d * 0.30f, 1.2f);
        g.setColour (Colours::white); g.fillPath (tick, AffineTransform::rotation (angle).translated (r.getCentre()));
    }

    void drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (over ? C::panelDark().brighter (0.15f) : C::panelDark()); g.fillRoundedRectangle (r, 4.0f);
        g.setColour (Colour (0xff4a4f8a)); g.drawRoundedRectangle (r, 4.0f, 1.0f);
        auto led = Rectangle<float> (r.getX() + 8.0f, r.getCentreY() - 5.0f, 14.0f, 10.0f);
        g.setColour (b.getToggleState() ? C::mint() : Colour (0xff2d3060)); g.fillRoundedRectangle (led, 2.0f);
        g.setColour (C::text());
        g.setFont (textFont (13.0f));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (28.0f).reduced (2.0f, 0.0f), Justification::centredLeft, true);
    }
};

// The Studio 87 cat head: the owner's own artwork, see LOGO.txt (not covered by the source licence).
static void drawStudioCat (Graphics& g, Rectangle<float> area)
{
    static const Path head = Drawable::parseSVGPath ("M-210 0 L-81 74 Q0 40 81 74 L210 0 L208 185 C200 300 105 365 0 395 C-105 365 -200 300 -208 185 Z");
    static const Path eyes = Drawable::parseSVGPath ("M153 164 C105 153 50 193 33 243 C88 255 144 223 153 164 Z M-153 164 C-105 153 -50 193 -33 243 C-88 255 -144 223 -153 164 Z");
    const auto t = RectanglePlacement (RectanglePlacement::centred).getTransformToFit (Rectangle<float> (-222.0f, -12.0f, 444.0f, 420.0f), area);
    Path h (head), e (eyes); h.applyTransform (t); e.applyTransform (t);
    g.setColour (Colour (0xff0E0D0C)); g.fillPath (h);
    g.setColour (Colour (0xffF4EFE6)); g.strokePath (h, PathStrokeType (jmax (1.2f, area.getWidth() * 0.035f), PathStrokeType::curved)); g.fillPath (e);
}

static void titleText (Graphics& g, const String& s, Rectangle<int> r)
{
    g.setColour (C::title()); g.setFont (textFont (14.0f, Font::bold));
    g.drawText (s.toUpperCase(), r, Justification::centredLeft);
}

static void panelBox (Graphics& g, Rectangle<int> r, const String& title)
{
    g.setColour (C::panel()); g.fillRoundedRectangle (r.toFloat(), 6.0f);
    g.setColour (Colour (0xff3d4278)); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
    if (title.isNotEmpty()) { titleText (g, title, Rectangle<int> (r.getX() + 14, r.getY() + 8, r.getWidth() - 28, 22)); g.setColour (Colour (0xff3d4278)); g.drawHorizontalLine (r.getY() + 34, (float) r.getX() + 14, (float) r.getRight() - 14); }
}

// ---- knob with value chip and label -------------------------------------------------------------
// The chip shows the real value. Double click it to type one ("140 bpm", "2.5s", "1/8d"). The wheel moves one step at a time.
class KnobCell : public Component, public SettableTooltipClient
{
    struct Knob : Slider
    {
        std::function<bool (int)> onStep;
        void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { const float d = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX; if (std::abs (d) < 1.0e-6f || ! isEnabled()) return;
            if (! (onStep && onStep ((d > 0 ? 1 : -1) * (e.mods.isShiftDown() ? 10 : 1)))) Slider::mouseWheelMove (e, w);
        }
    };
public:
    explicit KnobCell (Mx400Processor& p) : proc (p)
    {
        addAndMakeVisible (slider);
        slider.setSliderStyle (Slider::RotaryVerticalDrag);
        slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        slider.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
        slider.setMouseDragSensitivity (220);
        slider.setScrollWheelEnabled (true);
        slider.onValueChange = [this] { tick(); };
        slider.onStep = [this] (int by)
        {
            if (index < 0) return false;
            const auto b = proc.bound (index);
            if (b.scale == nullptr) return false;
            set (knobOf (*b.scale, stepOf (*b.scale, (float) slider.getValue()) + by)); return true;
        };
        addChildComponent (edit); edit.setJustification (Justification::centred); edit.setFont (textFont (12.0f)); edit.setSelectAllWhenFocused (true);
        edit.onReturnKey = [this] { finishEdit (true); }; edit.onEscapeKey = [this] { finishEdit (false); }; edit.onFocusLost = [this] { finishEdit (false); };
        setVisible (false);
    }
    void bind (const String& labelText, const String& paramId, const String& tip)
    {
        att.reset(); edit.setVisible (false);
        label = labelText; index = mxp::indexOf (paramId.toStdString()); prm = proc.apvts.getParameter (paramId);
        if (prm != nullptr) att = std::make_unique<SliderParameterAttachment> (*prm, slider, nullptr);
        slider.setTooltip (tip); setTooltip (tip);
        setVisible (true); shown = {}; tick(); repaint();
    }
    void unbind() { att.reset(); prm = nullptr; index = -1; setVisible (false); }
    void tick()
    {
        if (prm == nullptr) return;
        const String t = index >= 0 ? proc.textFor (index, (float) slider.getValue()) : prm->getCurrentValueAsText();
        if (t != shown) { shown = t; repaint(); }
    }
    void paint (Graphics& g) override
    {
        auto chip = chipArea();
        g.setColour (C::graph()); g.fillRoundedRectangle (chip.toFloat(), 3.0f);
        g.setColour (C::sky()); g.setFont (textFont (Font::getDefaultMonospacedFontName(), 12.0f, Font::plain));
        g.drawFittedText (shown, chip.reduced (2, 0), Justification::centred, 1, 0.7f);
        g.setColour (C::text()); g.setFont (textFont (12.0f));
        g.drawFittedText (label, getLocalBounds().removeFromBottom (15), Justification::centred, 1, 0.75f);
    }
    void mouseDoubleClick (const MouseEvent& e) override { if (prm != nullptr && chipArea().expanded (0, 2).contains (e.getPosition())) { edit.setBounds (chipArea().expanded (0, 2)); edit.setText (shown, false); edit.setVisible (true); edit.grabKeyboardFocus(); edit.selectAll(); } }
    void resized() override { auto r = getLocalBounds().withTrimmedTop (18).withTrimmedBottom (16); slider.setBounds (r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight() + 6), r.getHeight())); }
private:
    Rectangle<int> chipArea() const { return getLocalBounds().removeFromTop (17).withSizeKeepingCentre (jmin (getWidth() - 2, 84), 17); }
    void set (float v) { if (prm == nullptr) return; prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture(); }
    void finishEdit (bool use)
    {
        if (! edit.isVisible()) return;
        edit.setVisible (false);
        if (! use) return;
        const auto t = edit.getText().trim();
        if (t.isEmpty()) return;
        if (index >= 0) set (proc.knobFor (index, t, (float) slider.getValue()));
        else { double v = t.getDoubleValue(); if (t.containsIgnoreCase ("k")) v *= 1000.0; const auto r = prm->getNormalisableRange(); set (jlimit (r.start, r.end, (float) v)); }
    }
    Mx400Processor& proc;
    Knob slider; TextEditor edit;
    std::unique_ptr<SliderParameterAttachment> att;
    RangedAudioParameter* prm = nullptr; int index = -1;
    String label, shown;
};

static String paramKey (const String& key)
{
    if (key == "effectType") return "type";
    if (key == "mixFront") return "mix";
    return key;
}

static String tipFor (const Control& c, const Map& m)
{
    String t (c.label);
    if (c.fixed || c.key == "tempo")
    {
        t += "  (MIDI CC " + String (c.cc) + ", raw value 0 to 127).";
        for (const auto& o : printedOverlaps (m)) if (o.cc == c.cc) { t += "\nThe manual prints CC " + String (c.cc) + " for two controls in this map: check on the unit."; break; }
        return t;
    }
    if (c.cc < 0) return t + ". This one needs the two-way link: the manual lists no MIDI CC for it.";
    return t + ". Double click the value to type one, turn the mouse wheel for single steps (Shift: ten).\nConnected over USB the exact value is sent. Without that, MIDI CC " + String (c.cc) + " goes out and the unit rounds it.";
}

static void axisText (Graphics& g, const String& s, float x, float y, Justification j = Justification::centred) { g.setColour (C::muted()); g.setFont (textFont (9.5f)); g.drawText (s, Rectangle<float> (x - 30, y, 60, 11), j); }

// ---- live picture of what the effect does, drawn from the real values ----
class GraphView : public Component
{
public:
    GraphView (Mx400Processor& p, int effect) : proc (p), e (effect) {}
    void setFamily (const String& g, const String& n) { group = g; name = n; last = {}; repaint(); }
    void tick() { String k; for (const char* key : kKnobKeys) k << String (proc.apvts.getRawParameterValue ("e" + String (e) + "_" + key)->load(), 3) << ","; k << proc.effectTypeId (e); if (k != last) { last = k; repaint(); } }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (C::graph()); g.fillRoundedRectangle (r, 4.0f);
        const auto a = r.reduced (26.0f, 5.0f).withTrimmedBottom (9.0f);
        const auto ctx = proc.context (e); const auto ids = effectParams (proc.effectTypeId (e));
        auto step = [&] (std::initializer_list<int> want) { for (size_t i = 0; i < ids.size(); ++i) for (int w : want) if (ids[i] == w) return stepOf (*scaleOf (w), proc.apvts.getRawParameterValue ("e" + String (e) + "_" + kKnobKeys[i])->load()); return -1; };
        auto num = [&] (std::initializer_list<int> want, double def) { const int s = step (want); if (s < 0) return def; for (int w : want) for (int id : ids) if (id == w) return numberAt (*scaleOf (w), s); return def; };
        auto timeAxis = [&] (double total) { const double steps[] = { 5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000 }; double st = 10000; for (double q : steps) if (total / q <= 7) { st = q; break; } for (double t = 0; t <= total + 0.1; t += st) { const float x = a.getX() + (float) (t / total) * a.getWidth(); g.setColour (C::line()); g.drawVerticalLine ((int) x, a.getY(), a.getBottom()); if (t > 0) axisText (g, st < 1000 && total < 1500 ? String ((int) t) + "ms" : String (t / 1000.0, st < 1000 ? 2 : 0) + "s", x, a.getBottom() + 1); } };
        auto dbLine = [&] (double db, double y01) { const float y = a.getY() + (float) y01 * a.getHeight(); g.setColour (C::line()); g.drawHorizontalLine ((int) y, a.getX(), a.getRight()); axisText (g, String (db, 0), a.getX() - 13, y - 5); };
        Path p;
        if (group == "Reverb")
        {
            const double pre = num ({ 1929, 1937 }, 0); const int rtStep = step ({ 1931, 1956 }), type = proc.effectTypeId (e); const bool shaped = step ({ 1932 }) >= 0, reverse = type == 1131;
            const double rt = rtStep >= 0 ? reverbMs (rtStep, ctx) : shaped ? num ({ 1932 }, 500) : 250.0 * num ({ 1953 }, 8) / 8.0, total = jmax (100.0, pre + rt * (shaped ? 1.25 : 1.05));
            timeAxis (total); for (int d = 0; d <= 60; d += 20) dbLine (-d, d / 60.0);
            auto X = [&] (double t) { return a.getX() + (float) (t / total) * a.getWidth(); }; auto Y = [&] (double db) { return a.getY() + (float) jlimit (0.0, 1.0, -db / 60.0) * a.getHeight(); };
            p.startNewSubPath (X (pre), a.getBottom());
            if (shaped) { p.lineTo (X (pre), Y (reverse ? -40 : -3)); p.lineTo (X (pre + rt), Y (reverse ? 0 : -6)); p.lineTo (X (pre + rt), a.getBottom()); }
            else { p.lineTo (X (pre), Y (0)); p.lineTo (X (pre + rt), Y (-60)); }
            { Path f (p); f.closeSubPath(); g.setColour (C::sky().withAlpha (0.22f)); g.fillPath (f); } g.setColour (C::sky()); g.strokePath (p, PathStrokeType (1.8f));
            if (const int er = step ({ 1944, 1945, 1947 }); er >= 0) { const double t = num ({ 1944, 1945, 1947 }, 1), lv = std::abs (num ({ 1946, 1948 }, 0)); if (lv > 0) { g.setColour (C::amber()); const float y = Y (20.0 * std::log10 (lv / 99.0)); g.fillRect (X (pre + t) - 1.5f, y, 3.0f, a.getBottom() - y); } }
        }
        else if (group == "Delay")
        {
            const double gap = ctx.tempoMs * delayCoef (jmax (0, step ({ 1869 }))), fb = jmin (0.99, num ({ 1863 }, 0) / 99.0); const bool hold = step ({ 1863 }) == 100; const double g1 = gap > 0 ? jmin (gap, step ({ 1868 }) >= 0 ? 5000.0 : 2500.0) : 0, total = jmax (100.0, g1 * 6.5);
            timeAxis (total); for (int d = 0; d <= 60; d += 20) dbLine (-d, d / 60.0);
            double amp = 1; auto bar = [&] (double t, double v, Colour c) { const double db = 20 * std::log10 (jmax (1e-4, v)); if (db < -60 || t > total) return; const float x = a.getX() + (float) (t / total) * a.getWidth(), y = a.getY() + (float) (-db / 60) * a.getHeight(); g.setColour (c); g.fillRect (x - 1.5f, y, 3.0f, a.getBottom() - y); };
            bar (0, 1, Colours::white);
            for (int i = 1; i < 8 && g1 > 0; ++i) { if (step ({ 1881 }) >= 0) { bar (g1 * (i - 1) + g1 * num ({ 1881 }, 100) / 100, amp * num ({ 1882 }, 0) / 99, C::sky()); bar (g1 * (i - 1) + g1 * num ({ 1884 }, 100) / 100, amp * num ({ 1885 }, 0) / 99, C::mint()); } else bar (g1 * i, amp, C::sky()); amp *= hold ? 1.0 : fb; }
        }
        else if (group == "Modulation")
        {
            const bool hz = step ({ 843, 907, 969, 1159, 1288 }) >= 0; const double f = hz ? num ({ 843, 907, 969, 1159, 1288 }, 1) : 0.2 + num ({ 837, 902, 962, 1156, 1346, 1284 }, 30) / 99.0 * 5.0, d = num ({ 838, 903, 963, 1155, 1285, 1350 }, 60) / 99.0; const double secs = 2.0;
            const int wave = jmax (0, step ({ 910, 972, 1160 })), wave2 = step ({ 846, 1289 }); const int w = wave2 >= 0 ? wave2 : step ({ 910, 972, 1160 }) < 0 ? 1 : wave; const double ph = num ({ 911, 1161, 1290 }, 0) / 360.0;
            if (hz) timeAxis (secs * 1000);
            auto lfo = [w] (double x) { const double q = x - std::floor (x), tri = 4 * std::abs (q - 0.5) - 1; if (w == 0) return -tri; if (w == 2) return std::round (-tri * 4) / 4; if (w == 3) { const auto k = (uint32_t) std::floor (x * 2 + 9) * 2654435761u; return (double) ((k >> 12) & 1023) / 511.5 - 1; } return std::sin (q * MathConstants<double>::twoPi); };
            for (int side = 1; side >= 0; --side) { if (side == 1 && ph <= 0) continue; Path q; for (int i = 0; i <= 400; ++i) { const double t = i / 400.0; const float x = a.getX() + (float) t * a.getWidth(), y = a.getCentreY() - (float) (lfo (t * secs * f + (side ? ph : 0)) * jmax (0.04, d)) * a.getHeight() * 0.46f; if (i == 0) q.startNewSubPath (x, y); else q.lineTo (x, y); } g.setColour (side ? C::amber().withAlpha (0.8f) : C::mint()); g.strokePath (q, PathStrokeType (1.6f)); }
        }
        else
        {
            const double ratios[] = { 1.2, 1.5, 1.8, 2, 2.5, 3, 4, 5, 8, 10, 20, 1000 }; const double ratio = ratios[jlimit (0, 11, jmax (0, step ({ 195, 3074 })))];
            if (step ({ 3075 }) >= 0)
            {
                const double fc = num ({ 3075 }, 4) * 1000, bw[] = { 4, 8, 12, 16, 20, 24 }; const double q = 1.4427 * bw[jlimit (0, 5, jmax (0, step ({ 3076 })))];
                auto X = [&] (double f) { return a.getX() + (float) (std::log (f / 1000.0) / std::log (20.0)) * a.getWidth(); };
                for (double f : { 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 }) { g.setColour (C::line()); g.drawVerticalLine ((int) X (f), a.getY(), a.getBottom()); axisText (g, String (f / 1000, 0) + "k", X (f), a.getBottom() + 1); }
                for (int d = 0; d <= 18; d += 6) dbLine (-d, d / 18.0);
                for (int i = 0; i <= 600; ++i) { const double f = 1000 * std::pow (20.0, i / 600.0), z = q * (f / fc - fc / f), dip = 12.0 * (1 - 1 / ratio) / (1 + z * z); const float x = X (f), y = a.getY() + (float) (dip / 18) * a.getHeight(); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            }
            else
            {
                const double thr = num ({ 202 }, -20), gain = num ({ 203 }, 0); const bool soft = step ({ 206 }) == 0;
                auto X = [&] (double db) { return a.getX() + (float) ((db + 70) / 70) * a.getWidth(); }; auto Y = [&] (double db) { return a.getY() + (float) jlimit (0.0, 1.0, (12 - db) / 82) * a.getHeight(); };
                for (int d = -60; d <= 0; d += 20) { g.setColour (C::line()); g.drawVerticalLine ((int) X (d), a.getY(), a.getBottom()); axisText (g, String (d) + "dB", X (d), a.getBottom() + 1); dbLine (d, (12.0 - d) / 82); }
                for (int i = 0; i <= 140; ++i) { const double x = -70 + i * 0.5, over = x - thr, y = (soft && std::abs (over) < 5 ? x + (1 / ratio - 1) * (over + 5) * (over + 5) / 20 : over > 0 ? thr + over / ratio : x) + gain; if (i == 0) p.startNewSubPath (X (x), Y (y)); else p.lineTo (X (x), Y (y)); }
            }
            g.setColour (C::amber()); g.strokePath (p, PathStrokeType (1.8f));
        }
    }
private:
    Mx400Processor& proc; int e;
    String group, name, last;
};

// ---- one effect: list, tempo, bypass, picture, up to 12 knobs ------------------------------------
class EffectPanel : public Component
{
public:
    EffectPanel (Mx400Processor& p, int effectNumber, bool surroundOnly)
        : graph (p, effectNumber), proc (p), e (effectNumber), forceSurround (surroundOnly)
    {
        addAndMakeVisible (fxBox); addAndMakeVisible (tempo); addAndMakeVisible (bypass); addAndMakeVisible (graph);
        fxBox.onChange = [this]
        {
            if (updating) return;
            const auto& types = effectTypes (map().kind); const int i = fxBox.getSelectedId() - 1;
            proc.setSetting (viewKey().toRawUTF8(), fxBox.getText());
            if (isPositiveAndBelow (i, (int) types.size())) proc.setUnitEffect (e, types[(size_t) i].id);
            rebuild();
        };
        tempo.setButtonText ("Tempo"); tempo.setTooltip ("Tap tempo: click in time with the music, the Tempo knob follows. Without the two-way link the taps go to the MX400 as MIDI.");
        tempo.onClick = [this] { proc.tapTempo (e); };
        bypass.setButtonText ("Bypass");
        bypass.setTooltip ("Bypass this effect. What you hear then depends on the unit's System > Bypass Select (Dry, Mute, Input Dry or Input Mute).");
        for (int i = 0; i < 12; ++i) { main.push_back (std::make_unique<KnobCell> (p)); addAndMakeVisible (*main.back()); }
        fxBox.setTooltip ("The effect in this slot. Connected over USB: choosing one loads it on the MX400. Without the two-way link it only changes the knobs shown here, so pick what the unit shows.");
    }

    int program() const { return e >= 3 ? 1 : 0; }
    const Map& map() const { return forceSurround ? surroundMap() : proc.mapForProgram (program()); }
    String viewKey() const { return Mx400Processor::viewKey (map(), e); }
    void tick() { if (! isShowing()) return; graph.tick(); for (auto& k : main) if (k->isVisible()) k->tick(); }

    void rebuild()
    {
        const auto& m = map();
        const int slot = (e - 1) % 2;
        setVisible (forceSurround || proc.effectExists (e));
        if (! isVisible()) return;

        updating = true;
        fxBox.clear (dontSendNotification);
        const auto& types = effectTypes (m.kind);
        for (size_t i = 0; i < types.size(); ++i) fxBox.addItem (types[i].name, (int) i + 1);
        const int ti = jmax (0, typeIndexByName (m.kind, proc.getStr (viewKey().toRawUTF8()).toStdString())), type = types[(size_t) ti].id;
        const int idx = jmax (0, effectIndex (m, types[(size_t) ti].row));
        fxBox.setSelectedId (ti + 1, dontSendNotification);
        updating = false;

        const auto& row = m.effects[(size_t) idx];
        graph.setFamily (row.group, row.name);
        bypassAtt.reset();
        if (auto* prm = proc.apvts.getParameter ("e" + String (e) + "_bypass"))
            bypassAtt = std::make_unique<ButtonParameterAttachment> (*prm, bypass, nullptr);
        tempo.setVisible (String (row.group) == "Delay");

        for (auto& k : main) k->unbind();
        used = 0;
        for (const auto& c : controlsFor (m, idx, slot))
        {
            const String key (c.key);
            if (! (key.startsWithChar ('p') || key.startsWithChar ('x')) || used >= main.size()) continue;
            Control k = c; const int id = paramIdFor (m.kind, type, c.key); if (id == 1736) k.label = "High Cut"; if (id == 1931) k.label = "Mid RT";
            main[used++]->bind (k.label, "e" + String (e) + "_" + paramKey (key), tipFor (k, m));
            if (m.kind == MapKind::Surround && key == "p3" && used < main.size()) main[used++]->bind ("Shape", "e1_p4", tipFor ({ "p4", "Shape", -1, false }, m));
        }
        resized(); repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (13, 0); r.removeFromTop (42);
        auto head = r.removeFromTop (28);
        bypass.setBounds (head.removeFromRight (90)); head.removeFromRight (6); tempo.setBounds (head.removeFromRight (80));
        fxBox.setBounds (head.removeFromLeft (220));
        r.removeFromTop (8);
        const bool tall = getHeight() > 300; graph.setBounds (r.removeFromTop (tall ? 74 : 92)); r.removeFromTop (8);
        const int cols = tall ? 6 : jmax (6, (int) used), cw = r.getWidth() / cols, h = tall ? 84 : 88;
        for (size_t i = 0; i < main.size(); ++i) main[i]->setBounds (r.getX() + (int) i % cols * cw, r.getY() + (int) i / cols * (h + 2), cw, h);
    }
    void paint (Graphics& g) override { panelBox (g, getLocalBounds(), "Effect " + String (e)); }

    ComboBox fxBox; TextButton tempo;
    ToggleButton bypass;
    GraphView graph;
    std::vector<std::unique_ptr<KnobCell>> main;
private:
    Mx400Processor& proc;
    int e; bool forceSurround; size_t used = 0;
    bool updating = false;
    std::unique_ptr<ButtonParameterAttachment> bypassAtt;
};

// ---- how the audio gets to the MX400 -------------------------------------------------------------
class IoPanel : public Component
{
    struct Box : ComboBox { std::function<void()> before; void showPopup() override { if (before) before(); ComboBox::showPopup(); } };
public:
    explicit IoPanel (Mx400Processor& p) : proc (p)
    {
        for (auto* b : { &insert, &direct }) { addAndMakeVisible (*b); b->setRadioGroupId (96); b->setClickingTogglesState (true); }
        insert.setButtonText ("DAW insert"); direct.setButtonText ("Direct I/O (beta)");
        insert.setTooltip ("Your DAW's own hardware insert sends to the MX400 and brings it back (Bitwig HW FX, Studio One Pipeline, Live External Audio Effect). Put this plugin behind it.");
        direct.setTooltip ("Load the plugin alone on a return track: it sends that track to the MX400 through your interface and brings the sound back by itself. The interface must allow a second program besides the DAW, at the same sample rate.");
        insert.onClick = [this] { proc.setDirect (false); refresh(); }; direct.onClick = [this] { proc.setDirect (true); refresh(); };
        for (int k = 0; k < 2; ++k)
        {
            auto& b = box[k]; addAndMakeVisible (b); b.setTextWhenNothingSelected ("choose..."); b.before = [this] { scan(); };
            b.setTooltip (k == 0 ? "The interface output pair that is wired to the MX400's input. In Surround the next pair carries the rear." : "The interface input pair that comes back from the MX400. In Surround the next pair is the rear return.");
            b.onChange = [this, k] { if (updating) return; const int i = box[k].getSelectedId() - 1; if (isPositiveAndBelow (i, (int) entries[k].size())) proc.chooseIo (k == 0, entries[k][(size_t) i].id); };
        }
        addAndMakeVisible (find); find.setButtonText ("Find my MX400"); find.setTooltip ("Plays a short quiet sweep out of each pair of your interface and listens where it comes back, then picks that pair and measures the latency. Skips speakers, headphones and screens. Turn your monitors down first, and stop other sounds. The DAW has to be running audio. Click again to stop.");
        find.onClick = [this] { proc.findIo(); refresh(); };
        addAndMakeVisible (ping); ping.setButtonText ("Ping latency"); ping.setTooltip ("Sends a short quiet sweep through the MX400, measures how long it takes to come back, and tells the DAW to make up for it. Needs Direct I/O. With the two-way link both effects go dry for a moment by themselves.");
        ping.onClick = [this] { proc.pingIo(); };
        refresh();
    }
    void refresh()
    {
        const bool d = proc.directMode(); insert.setToggleState (! d, dontSendNotification); direct.setToggleState (d, dontSendNotification);
        ping.setEnabled (d && ! proc.pinging() && ! proc.finding()); find.setEnabled (d); find.setButtonText (proc.finding() ? "Stop looking" : "Find my MX400");
        updating = true; const char* key[] = { "ioOut", "ioIn" };
        for (int k = 0; k < 2; ++k)
        {
            const auto id = proc.getStr (key[k]); int at = 0; for (size_t i = 0; i < entries[k].size(); ++i) if (entries[k][i].id == id) at = (int) i + 1;
            if (at > 0) box[k].setSelectedId (at, dontSendNotification); else if (id.isNotEmpty()) box[k].setText (DirectIo::labelOf (id), dontSendNotification);
            box[k].setEnabled (d);
        }
        updating = false; status = d ? (proc.io.lost() ? String ("The interface stopped answering.") : proc.ioStatus()) : String ("The DAW makes up for the latency."); repaint();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (13, 0); r.removeFromTop (44); auto s = r.removeFromTop (30); insert.setBounds (s.removeFromLeft (s.getWidth() / 2 - 3)); s.removeFromLeft (6); direct.setBounds (s);
        r.removeFromTop (8); for (auto& b : box) { b.setBounds (r.removeFromTop (28).withTrimmedLeft (66)); r.removeFromTop (6); }
        r.removeFromTop (4); auto q = r.removeFromTop (28); ping.setBounds (q.removeFromLeft (110)); q.removeFromLeft (6); find.setBounds (q.removeFromLeft (130)); r.removeFromTop (4); line = r.removeFromTop (24); note = r.withTrimmedBottom (8);
    }
    void paint (Graphics& g) override
    {
        panelBox (g, getLocalBounds(), "I/O: how the audio gets to the MX400");
        g.setColour (C::muted()); g.setFont (textFont (12.5f)); g.drawText ("Send to", box[0].getBounds().withX (13).withWidth (60), Justification::centredLeft); g.drawText ("Return", box[1].getBounds().withX (13).withWidth (60), Justification::centredLeft);
        g.setColour (C::sky()); g.drawFittedText (status, line, Justification::centredLeft, 2, 0.8f);
        g.setColour (C::muted()); g.setFont (textFont (11.0f)); g.drawFittedText (proc.directMode() ? "The plugin talks to your interface itself: use it alone on a return track, 100% wet, then press Ping once." : "Put this plugin behind your DAW's hardware insert. Or choose Direct I/O to use the MX400 like any plugin on a return track.", note, Justification::topLeft, 3);
    }
private:
    void scan()
    {
        updating = true;
        for (int k = 0; k < 2; ++k) { entries[k] = proc.io.list (k == 0); box[k].clear (dontSendNotification); int i = 1; for (auto& x : entries[k]) box[k].addItem (x.label, i++); }
        updating = false; refresh();
    }
    Mx400Processor& proc; TextButton insert, direct, ping, find; Box box[2]; std::vector<DirectIo::Entry> entries[2]; Rectangle<int> line, note; String status; bool updating = false;
};

// ---- return ducker (the Scaredy Cat curve engine) -------------------------------------------------
class DuckPanel : public Component, public SettableTooltipClient
{
public:
    explicit DuckPanel (Mx400Processor& p) : proc (p), depth (p), rate (p), smooth (p)
    {
        addAndMakeVisible (on); on.setButtonText ("On"); on.setTooltip ("Ducks the sound that comes back from the MX400 in time with the DAW, so the reverb makes room for the kick. Works while the DAW plays.");
        onAtt = std::make_unique<ButtonParameterAttachment> (*proc.apvts.getParameter ("duck_on"), on, nullptr);
        addAndMakeVisible (shape); for (int i = 0; i < Ducker::kShapes; ++i) shape.addItem (scaredy::shapeName (i), i + 1); shape.setTooltip ("The shape of one duck.");
        shapeAtt = std::make_unique<ComboBoxParameterAttachment> (*proc.apvts.getParameter ("duck_shape"), shape, nullptr);
        for (auto* k : { &depth, &rate, &smooth }) addAndMakeVisible (*k);
        depth.bind ("Depth", "duck_depth", "How far the return goes down. You can also drag the curve up and down."); rate.bind ("Rate", "duck_rate", "One duck per bar, half, quarter, eighth or sixteenth note."); smooth.bind ("Smooth", "duck_smooth", "Rounds the corners so fast shapes do not click.");
        setTooltip ("Drag up or down to change the depth.");
    }
    void tick() { if (! isShowing()) return; for (auto* k : { &depth, &rate, &smooth }) k->tick(); String s = String (val ("duck_depth"), 1) + String (val ("duck_shape")) + String (val ("duck_rate")) + String (val ("duck_on")) + String (proc.ducker.phase.load(), 3); if (s != last) { last = s; repaint (graph); } }
    void resized() override
    {
        auto r = getLocalBounds().reduced (13, 0); r.removeFromTop (42); auto k = r.removeFromRight (240); for (auto* c : { &depth, &rate, &smooth }) c->setBounds (k.removeFromLeft (80).withHeight (88));
        r.removeFromRight (10); auto left = r.removeFromLeft (150); on.setBounds (left.removeFromTop (28)); left.removeFromTop (8); shape.setBounds (left.removeFromTop (28)); r.removeFromLeft (10); graph = r.withTrimmedBottom (12);
    }
    void paint (Graphics& g) override
    {
        panelBox (g, getLocalBounds(), "Return ducker: Scaredy Cat engine");
        g.setColour (C::graph()); g.fillRoundedRectangle (graph.toFloat(), 4.0f);
        auto a = graph.toFloat().reduced (30.0f, 8.0f); const float d = val ("duck_depth") * 0.01f; const int s = (int) val ("duck_shape"); const bool live = val ("duck_on") > 0.5f;
        for (int db : { 0, -3, -6, -12, -60 }) { const float y = a.getBottom() - (db <= -60 ? 0.0f : Decibels::decibelsToGain ((float) db)) * a.getHeight(); g.setColour (C::line()); g.drawHorizontalLine ((int) y, a.getX(), a.getRight()); axisText (g, db <= -60 ? String ("-inf") : String (db), a.getX() - 15, y - 5); }
        Path p; for (int i = 0; i <= 480; ++i) { const float t = (float) i / 120.0f, ph = i == 480 ? 1.0f : t - std::floor (t), v = 1.0f - d * (1.0f - proc.ducker.shapeAt (s, ph)); const float x = a.getX() + (float) i / 480.0f * a.getWidth(), y = a.getBottom() - v * a.getHeight(); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
        g.setColour (live ? Colour (0xffff7bb1) : C::muted()); g.strokePath (p, PathStrokeType (1.8f));
        if (const float ph = proc.ducker.phase.load(); live && ph >= 0) { const float x = a.getX() + ph * 0.25f * a.getWidth(), y = a.getBottom() - proc.ducker.gainNow.load() * a.getHeight(); g.setColour (Colours::white); g.fillEllipse (x - 4, y - 4, 8, 8); }
    }
    void mouseDown (const MouseEvent& e) override { grab = graph.contains (e.getPosition()); if (grab) { start = val ("duck_depth"); proc.apvts.getParameter ("duck_depth")->beginChangeGesture(); } }
    void mouseDrag (const MouseEvent& e) override { if (grab) { auto* q = proc.apvts.getParameter ("duck_depth"); q->setValueNotifyingHost (jlimit (0.0f, 1.0f, (start + (float) e.getDistanceFromDragStartY() * 100.0f / (float) jmax (1, graph.getHeight())) * 0.01f)); } }
    void mouseUp (const MouseEvent&) override { if (grab) proc.apvts.getParameter ("duck_depth")->endChangeGesture(); grab = false; }
private:
    float val (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    Mx400Processor& proc; ToggleButton on; ComboBox shape; KnobCell depth, rate, smooth; std::unique_ptr<ButtonParameterAttachment> onAtt; std::unique_ptr<ComboBoxParameterAttachment> shapeAtt; Rectangle<int> graph; String last; float start = 0; bool grab = false;
};

// ---- surround return folded to stereo with depth ---------------------------------------------------
class DepthPanel : public Component
{
public:
    explicit DepthPanel (Mx400Processor& p) : proc (p)
    {
        const char* n[] = { "Front", "Rear", "Rear tone", "Rear width" }; const char* id[] = { "sd_front", "sd_rear", "sd_tone", "sd_width" };
        const char* tip[] = { "Level of the front return: the close part of the room.", "Level of the rear return: the far part of the room.", "Makes the rear darker, which sounds further away.", "Width of the rear: 0% is mono, 100% is as it comes, 200% is extra wide." };
        for (int i = 0; i < 4; ++i) { knobs.add (new KnobCell (p)); addAndMakeVisible (knobs[i]); knobs[i]->bind (n[i], id[i], tip[i]); }
        addAndMakeVisible (on); on.setButtonText ("On"); on.setTooltip ("Folds the MX400's four surround outputs into stereo: front close, rear far. Needs the Surround configuration and a rear return: with Direct I/O that is the pair after the return pair, in a DAW insert it is this plugin's second input (Rear return).");
        onAtt = std::make_unique<ButtonParameterAttachment> (*proc.apvts.getParameter ("sd_on"), on, nullptr);
    }
    void tick() { if (isShowing()) for (auto* k : knobs) k->tick(); }
    void resized() override { on.setBounds (getWidth() - 73, 5, 60, 25); auto r = getLocalBounds().reduced (13, 0); r.removeFromTop (40); auto k = r.removeFromTop (88); const int w = k.getWidth() / 4; for (auto* c : knobs) c->setBounds (k.removeFromLeft (w)); note = r; }
    void paint (Graphics& g) override { panelBox (g, getLocalBounds(), "Surround to stereo depth"); g.setColour (C::muted()); g.setFont (textFont (11.0f)); g.drawText (proc.config() == Config::Surround ? "Front = close, rear = far" : "Active in Surround: front = close, rear = far", note, Justification::centredLeft); }
private:
    Mx400Processor& proc; OwnedArray<KnobCell> knobs; ToggleButton on; std::unique_ptr<ButtonParameterAttachment> onAtt; Rectangle<int> note;
};

// ---- left panel: program A/B, routing, mix ------------------------------------------------------
class RoutingPanel : public Component
{
public:
    RoutingPanel (Mx400Processor& p, std::function<void()> changed) : proc (p), onChanged (std::move (changed)), mixA (p), mixB (p)
    {
        for (auto* b : { &progA, &progB }) { addAndMakeVisible (*b); b->setRadioGroupId (91); b->setClickingTogglesState (true); }
        progA.setButtonText ("Program A"); progB.setButtonText ("Program B"); progA.setToggleState (true, dontSendNotification);
        progA.setTooltip ("Dual Stereo makes two separate stereo effect units out of the MX400: program A and program B, each with two effects and its own inputs and outputs. This shows the knobs of A.");
        progB.setTooltip ("Shows the knobs of program B, the second of the two effect units. You only hear it if something is connected to its own inputs and outputs. Only one of the two is needed for one stereo track.");
        progA.onClick = [this] { current = 0; onChanged(); };
        progB.onClick = [this] { current = 1; onChanged(); };
        addAndMakeVisible (routeBox);
        routeBox.setTooltip ("How the two effects are connected. Connected over USB: choosing one sets it on the MX400. Without the two-way link it only chooses the CC map, so pick what the unit shows.");
        routeBox.onChange = [this]
        {
            if (updating) return;
            proc.setSetting (proc.config() == Config::Surround ? "routingS" : current == 0 ? "routingA" : "routingB", routeBox.getSelectedId());
            proc.setUnitRouting (current, routeBox.getSelectedId());
            onChanged();
        };
        addAndMakeVisible (mixA); addAndMakeVisible (mixB);
        addAndMakeVisible (progBypass);
        progBypass.setButtonText ("Program bypass");
        progBypass.setTooltip ("Bypass the whole program (MIDI CC 120). What it does depends on the unit's System > Bypass Select (Dry, Mute, Input Dry or Input Mute). The manual does not print the on/off values: the plugin sends 127 for on and 0 for off (usual MIDI convention), verify on the unit.");
    }
    int current = 0;                                   // program being edited (Dual Stereo)
    void rebuild()
    {
        const auto cfg = proc.config();
        const bool dual = cfg == Config::DualStereo;
        if (! dual) current = 0;
        progA.setVisible (dual); progB.setVisible (dual);
        progA.setToggleState (current == 0, dontSendNotification); progB.setToggleState (current == 1, dontSendNotification);
        updating = true; routeBox.clear (dontSendNotification);
        for (auto n : cfg == Config::Surround ? StringArray { "2 in, 4 out", "4 in, 4 out" } : StringArray { "Dual Mono", "Cascade", "Parallel", "Mono Split", "Stereo" }) routeBox.addItem (n, routeBox.getNumItems() + 1);
        routeBox.setSelectedId (cfg == Config::Surround ? jlimit (1, 2, proc.getInt ("routingS", 1)) : proc.routingView (cfg == Config::Stereo ? 0 : current), dontSendNotification); updating = false;
        const int base = current * 2;
        const auto& m = proc.mapForProgram (current);
        if (cfg == Config::Surround)
        {
            mixA.bind ("Mix Front", "e1_mix", "Wet level of the front pair. Turn it full up on a return track.");
            mixB.bind ("Mix Rear", "e1_mixRear", "Wet level of the rear pair.");
        }
        else
        {
            const auto& col = m.columns[(size_t) columnIndex (m, "mix")];
            mixA.bind ("Mix 1", "e" + String (base + 1) + "_mix", "Wet amount of effect " + String (base + 1) + " (MIDI CC " + String (col.cc[0]) + "). On a return track use 99.");
            const bool two = ! (proc.routingView (cfg == Config::Stereo ? 0 : current) == 5);
            if (two) mixB.bind ("Mix 2", "e" + String (base + 2) + "_mix", "Wet amount of effect " + String (base + 2) + " (MIDI CC " + String (col.cc[1]) + ").");
            else mixB.unbind();
        }
        progBypassAtt.reset();
        if (auto* prm = proc.apvts.getParameter (current == 0 ? "a_gbypass" : "b_gbypass"))
            progBypassAtt = std::make_unique<ButtonParameterAttachment> (*prm, progBypass, nullptr);
        resized(); repaint();
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (13, 0); r.removeFromTop (42);
        if (progA.isVisible()) { auto seg = r.removeFromTop (26); progA.setBounds (seg.removeFromLeft (seg.getWidth() / 2 - 3)); seg.removeFromLeft (6); progB.setBounds (seg); r.removeFromTop (6); }
        routeBox.setBounds (r.removeFromTop (28));
        progBypass.setBounds (r.removeFromBottom (36).withTrimmedBottom (10));
        auto k = r.removeFromBottom (92).withHeight (86);
        diagram = r.reduced (0, 6);
        mixA.setBounds (k.removeFromLeft (k.getWidth() / 2)); mixB.setBounds (k);
    }
    void tick() { if (isShowing()) { mixA.tick(); mixB.tick(); } }
    void paint (Graphics& g) override
    {
        const auto cfg = proc.config();
        panelBox (g, getLocalBounds(), cfg == Config::DualStereo ? String (current == 0 ? "Input / routing: program A" : "Input / routing: program B") : cfg == Config::Surround ? String ("Surround mode") : String ("Input / routing"));
        if (cfg == Config::Surround)
        {   // the four real channels of the unit, seen from above
            g.setColour (C::graph()); g.fillRoundedRectangle (diagram.toFloat(), 4.0f); const auto d = diagram.toFloat().reduced (30, 10);
            auto spk = [&g] (float x, float y, const char* t, Colour c) { Rectangle<float> b (x - 24, y - 11, 48, 22); g.setColour (c); g.fillRoundedRectangle (b, 4.0f); g.setColour (Colours::white); g.setFont (textFont (12.0f, Font::bold)); g.drawText (t, b, Justification::centred); };
            spk (d.getX() + 24, d.getY() + 11, "L", Colour (0xff3d9a52)); spk (d.getRight() - 24, d.getY() + 11, "R", Colour (0xff3d9a52)); spk (d.getX() + 24, d.getBottom() - 11, "Ls", Colour (0xffb44040)); spk (d.getRight() - 24, d.getBottom() - 11, "Rs", Colour (0xffb44040));
            g.setColour (Colour (0xffa9b4e8)); g.fillEllipse (d.getCentreX() - 9, d.getCentreY() - 9, 18, 18); return;
        }
        const int routing = proc.routingView (cfg == Config::Stereo ? 0 : current);
        g.setColour (C::graph()); g.fillRoundedRectangle (diagram.toFloat(), 4.0f);
        auto box = [&] (float x, float y, const char* t, Colour c) { Rectangle<float> b (x, y, 40, 26); g.setColour (c); g.fillRoundedRectangle (b, 4.0f); g.setColour (Colours::white); g.setFont (textFont (13.0f, Font::bold)); g.drawText (t, b, Justification::centred); };
        auto ln = [&] (float x1, float y1, float x2, float y2) { g.setColour (C::muted()); g.drawLine (x1, y1, x2, y2, 1.5f); };
        const float cx = (float) diagram.getCentreX(), cy = (float) diagram.getCentreY(), x0 = (float) diagram.getX() + 24.0f, x1 = (float) diagram.getRight() - 24.0f;
        const Colour a = Colour (0xff3d9a52), b = Colour (0xffb44040);
        g.setColour (C::muted()); g.setFont (textFont (11.0f));
        g.drawText ("IN", diagram.getX() + 2, (int) cy - 8, 22, 16, Justification::centred); g.drawText ("OUT", diagram.getRight() - 26, (int) cy - 8, 26, 16, Justification::centred);
        switch (routing)
        {
            case 1: ln (x0, cy - 20, x1, cy - 20); ln (x0, cy + 20, x1, cy + 20); box (cx - 20, cy - 33, "1", a); box (cx - 20, cy + 7, "2", b); break;
            case 2: ln (x0, cy, x1, cy); box (cx - 60, cy - 13, "1", a); box (cx + 20, cy - 13, "2", b); break;
            case 3: ln (x0, cy, x1, cy); box (cx - 20, cy - 36, "1", a); box (cx - 20, cy + 10, "2", b); break;
            case 4: ln (x0, cy - 20, x1, cy - 20); ln (x0, cy + 20, x1, cy + 20); box (cx - 20, cy - 33, "1", a); box (cx - 20, cy + 7, "2", b); break;
            default: ln (x0, cy, x1, cy); box (cx - 20, cy - 13, "1", a); break;
        }
    }
    TextButton progA, progB;
    ComboBox routeBox;
private:
    Mx400Processor& proc; std::function<void()> onChanged;
    KnobCell mixA, mixB;
    ToggleButton progBypass;
    std::unique_ptr<ButtonParameterAttachment> progBypassAtt;
    Rectangle<int> diagram;
    bool updating = false;
};

// ---- program box in the header (LCD look) ------------------------------------------------------
class ProgramBox : public Component, public SettableTooltipClient
{
public:
    ProgramBox (Mx400Processor& p, int program) : proc (p), pr (program)
    {
        setTooltip ("Program " + String (pr == 0 ? "A" : "B") + ". The program loaded on the MX400. Click the name to pick another one, use the arrows or the mouse wheel, or click USER or FACT to switch between your own and the factory programs. Changing it loads it on the MX400. In Dual Stereo the green frame shows whose knobs you see below.");
    }
    int prog() const { return (int) std::lround (proc.apvts.getRawParameterValue (pr == 0 ? "a_prog" : "b_prog")->load()); }
    int bank() const { return (int) std::lround (proc.apvts.getRawParameterValue (pr == 0 ? "a_bank" : "b_bank")->load()); }
    void setProg (int v) { set (pr == 0 ? "a_prog" : "b_prog", jlimit (1, 99, v)); }
    void setBank (int v) { set (pr == 0 ? "a_bank" : "b_bank", v); }
    std::function<void()> onEdit; bool dual = false, editing = true;           // Dual Stereo: which of the two the knobs below belong to
    String nameOf (int b, int n) const { const auto u = proc.unitName (pr, b, n); if (u.isNotEmpty()) return u; return proc.getStr (("nick_" + String (proc.getInt ("config", 1)) + "_" + String (b) + "_" + String (n)).toRawUTF8()); }
    String nick() const
    {
        const auto v = proc.unitView(); const auto& st = v.state[pr];                // what the unit says it has loaded comes first
        if (v.online && pr < v.units && ! v.current[pr].empty() && (st.index < 0 || (st.bank == bank() && st.index + 1 == prog()))) return String (v.current[pr]);
        return nameOf (bank(), prog());
    }
    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f); const bool on = ! dual || editing;
        ColourGradient cg (Colour (on ? 0xff9fc0ff : 0xff6f7fb0), 0, r.getY(), Colour (on ? 0xff5d86e6 : 0xff46558c), 0, r.getBottom(), false);
        g.setGradientFill (cg); g.fillRoundedRectangle (r, 5.0f);
        if (dual && editing) { g.setColour (C::mint()); g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f); }
        g.setColour (Colour (0xff10163a));
        auto a = getLocalBounds(); auto text = [&g] (const String& t, Rectangle<int> where, float size, Justification j = Justification::centred) { g.setFont (textFont (size, Font::bold)); g.drawFittedText (t, where, j, 1, 0.6f); };
        text ("<", a.removeFromLeft (kArrow), 16.0f); text (bank() ? "USER" : "FACT", a.removeFromRight (kBank), 12.0f); text (">", a.removeFromRight (kArrow), 16.0f);
        if (dual) text (pr == 0 ? "A" : "B", a.removeFromLeft (kLetter), 18.0f);
        const String n = nick(); text (String (prog()).paddedLeft ('0', 2) + "  " + (n.isNotEmpty() ? n : String ("(name not read)")), a.reduced (4, 0), 16.0f, Justification::centredLeft);
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int w = getWidth(); if (onEdit) onEdit();
        if (e.x < kArrow) setProg (prog() - 1);
        else if (e.x > w - kBank) setBank (bank() ? 0 : 1);
        else if (e.x > w - kBank - kArrow) setProg (prog() + 1);
        else if (! dual || e.x > kArrow + kLetter)
        {
            PopupMenu m;
            for (int b = 1; b >= 0; --b)
            {
                m.addSectionHeader (b ? "User programs" : "Factory programs");
                for (int g = 0; g < 10; ++g)
                {
                    PopupMenu sub; for (int i = 1; i <= 10 && g * 10 + i <= 99; ++i) { const int n = g * 10 + i; sub.addItem (b * 100 + n, String (n) + "  " + nameOf (b, n), true, b == bank() && n == prog()); }
                    m.addSubMenu (String (g * 10 + 1) + " to " + String (jmin (99, g * 10 + 10)), sub);
                }
            }
            m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [this] (int id) { if (id > 0) { setBank (id / 100); setProg (id % 100); } });
        }
        repaint();
    }
    static constexpr int kArrow = 28, kBank = 54, kLetter = 30;
    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override { setProg (prog() + (w.deltaY > 0 ? 1 : -1)); repaint(); }
private:
    void set (const String& id, int v)
    {
        if (auto* prm = proc.apvts.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) v)); prm->endChangeGesture(); }
    }
    Mx400Processor& proc; int pr;
};

// ---- a question inside the plugin window (never a separate system window) ------------------------
class AskPanel : public Component
{
public:
    AskPanel()
    {
        for (auto* c : std::initializer_list<Component*> { &title, &text, &edit, &ok, &cancel }) addAndMakeVisible (c);
        title.setFont (textFont (18.0f, Font::bold)); title.setColour (Label::textColourId, C::title()); text.setJustificationType (Justification::topLeft);
        edit.setInputRestrictions (20, " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[]^_abcdefghijklmnopqrstuvwxyz{|}~");
        cancel.setButtonText ("Cancel"); cancel.onClick = [this] { setVisible (false); };
        ok.onClick = [this] { setVisible (false); if (yes) yes (edit.getText().trim()); };
        edit.onReturnKey = [this] { if (ok.isEnabled()) ok.triggerClick(); }; edit.onEscapeKey = [this] { setVisible (false); };
        edit.onTextChange = [this] { ok.setEnabled (! edit.isVisible() || edit.getText().trim().isNotEmpty()); };
    }
    void open (const String& t, const String& body, const String& action, const String& name, std::function<void (const String&)> f, bool withName = true)
    {
        title.setText (t, dontSendNotification); text.setText (body, dontSendNotification); ok.setButtonText (action); yes = std::move (f);
        edit.setVisible (withName); edit.setText (name, dontSendNotification); ok.setEnabled (! withName || name.trim().isNotEmpty());
        setVisible (true); toFront (true); if (withName) { edit.grabKeyboardFocus(); edit.selectAll(); }
    }
    void resized() override
    {
        box = getLocalBounds().withSizeKeepingCentre (560, 240); auto r = box.reduced (22, 18);
        title.setBounds (r.removeFromTop (30)); r.removeFromTop (6); text.setBounds (r.removeFromTop (66)); r.removeFromTop (6); edit.setBounds (r.removeFromTop (32));
        auto b = r.removeFromBottom (34); ok.setBounds (b.removeFromRight (120)); b.removeFromRight (8); cancel.setBounds (b.removeFromRight (120));
    }
    void paint (Graphics& g) override { g.fillAll (Colours::black.withAlpha (0.6f)); panelBox (g, box, {}); }
private:
    Label title, text; TextEditor edit; TextButton ok, cancel; Rectangle<int> box; std::function<void (const String&)> yes;
};

// ---- library: program grid, notes, SysEx capture ----------------------------------------------
class LibraryPage : public Component, private ListBoxModel
{
public:
    explicit LibraryPage (Mx400Processor& p) : proc (p)
    {
        for (auto* b : { &tabFactory, &tabUser, &tabFav }) { addAndMakeVisible (*b); b->setRadioGroupId (92); b->setClickingTogglesState (true); }
        tabFactory.setButtonText ("Factory"); tabUser.setButtonText ("User"); tabFav.setButtonText ("Favorites"); tabFactory.setToggleState (true, dontSendNotification);
        for (auto* b : { &tabFactory, &tabUser, &tabFav }) b->onClick = [this] { repaint(); };
        for (auto* b : { &targetA, &targetB }) { addAndMakeVisible (*b); b->setRadioGroupId (93); b->setClickingTogglesState (true); }
        targetA.setButtonText ("Program A"); targetB.setButtonText ("Program B"); targetA.setToggleState (true, dontSendNotification); targetA.onClick = targetB.onClick = [this] { refresh(); repaint(); };
        addAndMakeVisible (search); search.setTextToShowWhenEmpty ("Search", C::muted()); search.setTooltip ("Shows only programs whose name or note holds this text."); search.onTextChange = [this] { repaint(); };
        addAndMakeVisible (note); note.setTextToShowWhenEmpty ("Your note for this program", C::muted());
        note.setTooltip ("Your own note for this program, saved in the plugin only. Names read from the MX400 are shown in the grid.");
        note.onTextChange = [this] { proc.setSetting (nickKey (sel).toRawUTF8(), note.getText()); getParentComponent() ? getParentComponent()->repaint() : repaint(); };
        addAndMakeVisible (sendBtn); sendBtn.setButtonText ("Send to MX400");
        sendBtn.setTooltip ("Sends bank select and program change for the selected program to the MX400.");
        sendBtn.onClick = [this] { applySelection(); };
        addAndMakeVisible (list); list.setModel (this); list.setRowHeight (22);
        addAndMakeVisible (saveSel); saveSel.setButtonText ("Save selected .syx");
        addAndMakeVisible (saveAll); saveAll.setButtonText ("Save all");
        addAndMakeVisible (openDir); openDir.setButtonText ("Open folder");
        addAndMakeVisible (clearBtn); clearBtn.setButtonText ("Clear");
        addAndMakeVisible (importBtn); importBtn.setButtonText ("Import .syx (check only)");
        auto add = [this] (TextButton& b, const char* t, const char* tip) { addAndMakeVisible (b); b.setButtonText (t); b.setTooltip (tip); };
        add (fetchBtn, "Read names", "Reads the 99 factory and 99 user program names from the MX400 and shows them in the grid. Changes nothing on the unit.");
        add (readBtn, "Read loaded program", "Reads the program that is loaded on the MX400 now and sets the effects, routing and bypass here to match. Changes nothing on the unit.");
        add (storeBtn, "Store here...", "Stores the sound that is loaded on the MX400 into the selected User program. The old program is saved to a file first, and the result is read back and checked. Needs a backup.");
        add (renameBtn, "Rename...", "Gives the selected User program a new name on the MX400. Needs a backup.");
        add (deleteBtn, "Delete...", "The MX400 has no empty programs, so this leaves one called Empty with both effects bypassed. A copy of the old program is kept in a file first.");
        add (importBtn1, "Put file here...", "Puts one program from a file (such as a kept copy) into the selected User program.");
        deleteBtn.onClick = [this] { const auto old = proc.unitName (target(), 1, sel); ask.open ("Delete User " + String (sel) + "?", (old.isEmpty() ? String ("The program that is there now") : "\"" + old + "\"") + " is saved to a file first, then replaced by an empty one.", "Delete", {}, [this] (const String&) { proc.deleteProgram (target(), sel); }, false); };
        importBtn1.onClick = [this]
        {
            auto dir = Mx400Processor::replacedDir(); dir.createDirectory(); chooser = std::make_unique<FileChooser> ("Choose an MX400 program", dir, "*.syx");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
            { const auto f = fc.getResult(); if (f != File()) ask.open ("Put " + f.getFileNameWithoutExtension() + " into User " + String (sel) + "?", "The program that is there now is saved to a file first.", "Put it here", {}, [this, f] (const String&) { proc.importProgram (target(), sel, f); }, false); });
        };
        add (backupBtn, "Back up the MX400", "Saves everything the MX400 holds into one file on this computer. Changes nothing on the unit. Takes a few minutes.");
        add (restoreBtn, "Restore a backup...", "Puts a backup file back on the MX400 and replaces everything in it. A fresh backup of the current contents is made first.");
        add (backupDirBtn, "Open backups folder", "Shows the backup files on this computer.");
        fetchBtn.onClick = [this] { proc.fetchNames(); };
        readBtn.onClick = [this] { proc.readUnit(); };
        backupBtn.onClick = [this] { proc.backupUnit(); };
        backupDirBtn.onClick = [] { auto d = Mx400Processor::backupDir(); d.createDirectory(); d.revealToUser(); };
        storeBtn.onClick = [this] { const auto v = proc.unitView(); const auto old = proc.unitName (target(), 1, sel); ask.open ("Store the loaded sound in User " + String (sel) + "?", "This replaces " + (old.isEmpty() ? String ("the program that is there now") : "\"" + old + "\"") + ". A copy of the old program is saved to a file first.", "Store", v.current[target()], [this] (const String& n) { proc.storeProgram (target(), sel, n); }); };
        renameBtn.onClick = [this] { ask.open ("Rename User " + String (sel), "Only the name changes.", "Rename", proc.unitName (target(), 1, sel), [this] (const String& n) { proc.renameProgram (target(), sel, n); }); };
        restoreBtn.onClick = [this]
        {
            chooser = std::make_unique<FileChooser> ("Choose an MX400 backup", Mx400Processor::backupDir(), "*.syx");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
            { const auto f = fc.getResult(); if (f != File()) ask.open ("Restore " + f.getFileName() + "?", "This replaces every program and setting on the MX400. A backup of what it holds now is made first. Do not switch the unit off while it runs.", "Restore", {}, [this, f] (const String&) { proc.restoreUnit (f); }, false); });
        };
        addAndMakeVisible (unitLine); unitLine.setJustificationType (Justification::centredLeft);
        addChildComponent (ask);
        importBtn.setTooltip ("Reads a .syx file and tells you how many SysEx messages it holds. Nothing is sent.");
        addAndMakeVisible (status); status.setJustificationType (Justification::topLeft); status.setColour (Label::textColourId, C::muted());
        saveSel.onClick = [this]
        {
            const int i = list.getSelectedRow();
            auto f = proc.saveCapture (i);
            status.setText (f.exists() ? "Saved " + f.getFileName() + " in " + Mx400Processor::dataDir().getChildFile ("captures").getFullPathName() : "Select a capture first.", dontSendNotification);
        };
        saveAll.onClick = [this] { status.setText ("Saved " + String (proc.saveAllCaptures()) + " file(s) to " + Mx400Processor::dataDir().getChildFile ("captures").getFullPathName(), dontSendNotification); };
        openDir.onClick = [this] { auto d = Mx400Processor::dataDir().getChildFile ("captures"); d.createDirectory(); d.revealToUser(); };
        clearBtn.onClick = [this] { proc.clearCaptures(); refresh(); };
        importBtn.onClick = [this]
        {
            chooser = std::make_unique<FileChooser> ("Choose a .syx file", File(), "*.syx;*.mid;*.bin");
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
            {
                const auto f = fc.getResult(); if (f == File()) return;
                bool ok = false; const auto parts = Mx400Processor::readSyxFile (f, ok);
                size_t bytes = 0; for (auto& m : parts) bytes += m.size();
                status.setText (ok ? f.getFileName() + ": " + String ((int) parts.size()) + " SysEx message(s), " + String ((int) bytes) + " bytes, first: " + String (toHex (parts[0], 12)) + "\nChecked only. Nothing was sent."
                                   : f.getFileName() + ": no valid SysEx found.", dontSendNotification);
            });
        };
    }
    int target() const { return targetB.getToggleState() ? 1 : 0; }
    void setDual (bool d) { targetB.setVisible (d); targetA.setVisible (d); if (! d) targetA.setToggleState (true, dontSendNotification); }
    void refresh()
    {
        list.updateContent(); list.repaint();
        const auto v = proc.unitView();
        const bool can = v.online && ! v.busy, user = bankSel() == 1 && ! tabFav.getToggleState();
        for (auto* b : { &fetchBtn, &readBtn, &backupBtn, &restoreBtn }) b->setEnabled (can);
        for (auto* b : { &storeBtn, &renameBtn, &deleteBtn, &importBtn1 }) b->setEnabled (can && user && Mx400Processor::hasBackup());
        unitLine.setColour (Label::textColourId, v.failed ? C::amber() : v.online ? C::mint() : C::muted());
        unitLine.setText (v.status.isNotEmpty() ? v.status : String ("Two-way is off. Connect the MX400's USB cable and choose its ports in Settings."), dontSendNotification);
    }
    void visibilityChanged() override { if (isVisible()) refresh(); }

    int bankSel() const { return tabUser.getToggleState() ? 1 : 0; }
    String favKey (int p) const { return "fav_" + String (proc.getInt ("config", 1)) + "_" + String (bankSel()) + "_" + String (p); }
    String nickKey (int p) const { return "nick_" + String (proc.getInt ("config", 1)) + "_" + String (bankSel()) + "_" + String (p); }

    void resized() override
    {
        auto r = getLocalBounds();
        left = r.removeFromLeft (560).reduced (0, 0);
        auto lt = left.reduced (14, 8); lt.removeFromTop (30);
        auto tabs = lt.removeFromTop (28);
        tabFactory.setBounds (tabs.removeFromLeft (110)); tabs.removeFromLeft (6); tabUser.setBounds (tabs.removeFromLeft (110)); tabs.removeFromLeft (6); tabFav.setBounds (tabs.removeFromLeft (110));
        tabs.removeFromLeft (10); search.setBounds (tabs); lt.removeFromTop (8); grid = lt.removeFromTop (17 * 40);
        r.removeFromLeft (16);
        auto detail = r.removeFromTop (230); detailBox = detail;
        auto d = detail.reduced (14, 8); d.removeFromTop (30);
        auto tg = d.removeFromTop (28); targetA.setBounds (tg.removeFromLeft (110)); tg.removeFromLeft (6); targetB.setBounds (tg.removeFromLeft (110));
        d.removeFromTop (10); note.setBounds (d.removeFromTop (30));
        d.removeFromTop (10); auto acts = d.removeFromTop (32);
        sendBtn.setBounds (acts.removeFromLeft (150)); acts.removeFromLeft (6); readBtn.setBounds (acts.removeFromLeft (180)); acts.removeFromLeft (6); storeBtn.setBounds (acts.removeFromLeft (110)); acts.removeFromLeft (6); renameBtn.setBounds (acts.removeFromLeft (96)); acts.removeFromLeft (6); deleteBtn.setBounds (acts.removeFromLeft (84)); acts.removeFromLeft (6); importBtn1.setBounds (acts.removeFromLeft (120));
        d.removeFromTop (6); unitLine.setBounds (d.removeFromTop (24)); ask.setBounds (getLocalBounds());
        r.removeFromTop (16);
        sysexBox = r;
        auto s = r.reduced (14, 8); s.removeFromTop (30);
        auto br = s.removeFromTop (34).withTrimmedBottom (4);
        backupBtn.setBounds (br.removeFromLeft (180)); br.removeFromLeft (6); restoreBtn.setBounds (br.removeFromLeft (180)); br.removeFromLeft (6); fetchBtn.setBounds (br.removeFromLeft (120)); br.removeFromLeft (6); backupDirBtn.setBounds (br.removeFromLeft (180));
        s.removeFromTop (6);
        auto bt = s.removeFromBottom (30); status.setBounds (s.removeFromBottom (52));
        saveSel.setBounds (bt.removeFromLeft (140)); bt.removeFromLeft (6); saveAll.setBounds (bt.removeFromLeft (80)); bt.removeFromLeft (6); openDir.setBounds (bt.removeFromLeft (100)); bt.removeFromLeft (6); clearBtn.setBounds (bt.removeFromLeft (70)); bt.removeFromLeft (6);
        auto b2 = s.removeFromBottom (0); (void) b2;
        importBtn.setBounds (bt.removeFromLeft (170));
        list.setBounds (s);
    }
    void paint (Graphics& g) override
    {
        panelBox (g, left, "Programs"); panelBox (g, detailBox, "Selected program"); panelBox (g, sysexBox, "Backup and SysEx log");
        for (int i = 1; i <= 99; ++i)
        {
            auto c = cell (i);
            const bool fav = (bool) proc.apvts.state.getProperty (favKey (i).toRawUTF8(), false);
            const String un = proc.unitName (target(), bankSel(), i), nk = proc.getStr (nickKey (i).toRawUTF8()), n = un.isNotEmpty() ? un : nk, want = search.getText().trim();
            const bool hidden = want.isNotEmpty() && ! n.containsIgnoreCase (want) && ! nk.containsIgnoreCase (want) && want != String (i);
            if ((tabFav.getToggleState() && ! fav) || hidden) { g.setColour (C::graph().withAlpha (0.4f)); g.fillRoundedRectangle (c.toFloat(), 4.0f); continue; }
            const bool cur = (i == sel);
            g.setColour (cur ? C::on() : C::panelDark()); g.fillRoundedRectangle (c.toFloat(), 4.0f);
            g.setColour (Colour (0xff4a4f8a)); g.drawRoundedRectangle (c.toFloat().reduced (0.5f), 4.0f, 1.0f);
            g.setColour (cur ? Colours::white : C::sky()); g.setFont (textFont (11.0f, Font::bold));
            g.drawText (String (i).paddedLeft ('0', 2), c.withHeight (15).reduced (6, 0), Justification::centredLeft);
            g.setFont (textFont (12.0f)); g.setColour (C::text()); g.drawFittedText (n, c.withTrimmedTop (14).reduced (4, 1), Justification::centred, 1, 0.7f);
            if (fav) { g.setColour (C::amber()); g.setFont (textFont (12.0f)); g.drawText ("*", c.removeFromTop (14).removeFromRight (12), Justification::centred); }
        }
        g.setColour (C::muted()); g.setFont (textFont (11.0f));
        g.drawText ("Click to select, double click to load, right click to load, store, copy or save.", Rectangle<int> (left.getX() + 14, grid.getBottom() + 4, left.getWidth() - 28, 16), Justification::centredLeft);
        const auto in = proc.getStr ("inName");
        g.drawText (in.isEmpty() ? "No input chosen: pick the MX400's USB port in Settings." : "Listening on: " + in, Rectangle<int> (sysexBox.getX() + 14, sysexBox.getY() + 12, sysexBox.getWidth() - 28, 16), Justification::centredRight);
    }
    void mouseDown (const MouseEvent& e) override
    {
        const int i = hit (e.getPosition()); if (i < 0) return;
        if (e.mods.isPopupMenu()) { select (i); slotMenu(); return; }
        select (i);
    }
    void mouseDoubleClick (const MouseEvent& e) override { const int i = hit (e.getPosition()); if (i >= 0) { select (i); applySelection(); } }
    // Everything that can be done with the program under the mouse.
    void slotMenu()
    {
        const auto v = proc.unitView(); const bool can = v.online && ! v.busy, backup = Mx400Processor::hasBackup(), user = bankSel() == 1, dual = targetA.isVisible(); const int i = sel;
        const auto name = proc.unitName (target(), bankSel(), i); const String key = favKey (i); const String why = ! can ? " (connect the MX400 first)" : ! backup ? " (make a backup first)" : "";
        PopupMenu m; m.setLookAndFeel (&getLookAndFeel());
        m.addSectionHeader ((user ? "User " : "Factory ") + String (i).paddedLeft ('0', 2) + (name.isNotEmpty() ? "  " + name : String()));
        if (dual) { m.addItem (1, "Load as program A"); m.addItem (2, "Load as program B"); } else m.addItem (1, "Load on the MX400");
        m.addSeparator();
        if (user) m.addItem (3, "Store the loaded sound here..." + why, can && backup);
        PopupMenu to; for (int g = 0; g < 10; ++g)
        {
            PopupMenu part; for (int n = g * 10 + 1; n <= jmin (99, g * 10 + 10); ++n) { const auto un = proc.unitName (target(), 1, n); part.addItem (1000 + n, String (n).paddedLeft ('0', 2) + "  " + un, ! (user && n == i)); }
            to.addSubMenu ("User " + String (g * 10 + 1) + " to " + String (jmin (99, g * 10 + 10)), part);
        }
        m.addSubMenu ("Copy this program to" + why, to, can && backup);
        m.addSeparator(); m.addItem (4, "Save as a file..." + String (can ? "" : why), can);
        if (user) { m.addItem (5, "Put a file here..." + why, can && backup); m.addItem (6, "Rename..." + why, can && backup); m.addItem (7, "Delete..." + why, can && backup); }
        m.addSeparator(); m.addItem (8, "Favourite", true, (bool) proc.apvts.state.getProperty (key.toRawUTF8(), false));
        m.showMenuAsync (PopupMenu::Options(), [safe = SafePointer<LibraryPage> (this), i, key] (int r) { if (safe != nullptr && r > 0 && safe->sel == i) safe->slotCommand (r, key); });
    }
    void slotCommand (int r, const String& key)
    {
        if (r == 1 || r == 2) { if (targetA.isVisible()) (r == 1 ? targetA : targetB).setToggleState (true, sendNotificationSync); applySelection(); }
        else if (r == 3) storeBtn.onClick(); else if (r == 5) importBtn1.onClick(); else if (r == 6) renameBtn.onClick(); else if (r == 7) deleteBtn.onClick();
        else if (r == 4)
        {
            const int bank = bankSel(), from = sel; auto dir = Mx400Processor::dataDir().getChildFile ("programs"); dir.createDirectory();
            const auto n = proc.unitName (target(), bank, from);
            chooser = std::make_unique<FileChooser> ("Save this program", dir.getChildFile (File::createLegalFileName (n.isEmpty() ? "Program " + String (from) : n) + ".syx"), "*.syx");
            chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this, bank, from] (const FileChooser& fc) { const auto f = fc.getResult(); if (f != File()) proc.exportProgram (target(), bank, from, f.withFileExtension ("syx")); });
        }
        else if (r == 8) { proc.setSetting (key.toRawUTF8(), ! (bool) proc.apvts.state.getProperty (key.toRawUTF8(), false)); repaint(); }
        else if (r > 1000)
        {
            const int to = r - 1000, bank = bankSel(), from = sel; const auto old = proc.unitName (target(), 1, to), n = proc.unitName (target(), bank, from);
            ask.open ("Copy " + (n.isEmpty() ? "program " + String (from) : "\"" + n + "\"") + " to User " + String (to) + "?", "This replaces " + (old.isEmpty() ? String ("the program that is there now") : "\"" + old + "\"") + ". A copy of the old program is saved to a file first.", "Copy", {}, [this, bank, from, to] (const String&) { proc.copyProgram (target(), bank, from, to); }, false);
        }
    }
    void select (int i) { sel = i; note.setText (proc.getStr (nickKey (i).toRawUTF8()), dontSendNotification); repaint(); }
private:
    Rectangle<int> cell (int i) const { const int c = (i - 1) % 6, r = (i - 1) / 6; return Rectangle<int> (grid.getX() + c * 89, grid.getY() + r * 40, 86, 37); }
    int hit (Point<int> p) const { for (int i = 1; i <= 99; ++i) if (cell (i).contains (p)) return i; return -1; }
    void applySelection()
    {
        const String pre = target() == 0 ? "a" : "b";
        for (auto k : { String ("_bank"), String ("_prog") })
            if (auto* prm = proc.apvts.getParameter (pre + k))
            {
                const float v = k == "_bank" ? (float) bankSel() : (float) sel;
                prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); prm->endChangeGesture();
            }
        proc.resendPrograms();                          // sends even when the unit already shows this program
    }
    int getNumRows() override { return (int) proc.captures().size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        const auto c = proc.captures(); if (row >= (int) c.size()) return;
        if (selected) { g.setColour (C::on()); g.fillRect (0, 0, w, h); }
        g.setColour (C::text()); g.setFont (textFont (Font::getDefaultMonospacedFontName(), 11.5f, Font::plain));
        g.drawText (c[(size_t) row].when.formatted ("%H:%M:%S") + "  " + String ((int) c[(size_t) row].data.size()).paddedLeft (' ', 6) + " B  " + String (toHex (c[(size_t) row].data, 10)), 6, 0, w - 8, h, Justification::centredLeft, true);
    }
    Mx400Processor& proc;
    TextButton tabFactory, tabUser, tabFav, targetA, targetB, sendBtn, saveSel, saveAll, openDir, clearBtn, importBtn, fetchBtn, readBtn, storeBtn, renameBtn, deleteBtn, importBtn1, backupBtn, restoreBtn, backupDirBtn;
    Label unitLine; AskPanel ask;
    TextEditor note, search; ListBox list; Label status;
    Rectangle<int> left, grid, detailBox, sysexBox;
    int sel = 1;
    std::unique_ptr<FileChooser> chooser;
};

// ---- settings page -----------------------------------------------------------------------------
class SettingsPage : public Component
{
public:
    SettingsPage (Mx400Processor& p, std::function<void()> changed, std::function<void()> reset100) : proc (p), onChanged (std::move (changed))
    {
        auto row = [this] (ComboBox& c, const char* tip) { addAndMakeVisible (c); c.setTooltip (tip); };
        row (outBox, "The MIDI output that goes to the MX400 (its USB MIDI port or a 5-pin DIN interface).");
        row (inBox, "The MX400's own USB port, for the two-way link. The unit has no MIDI OUT socket, so a 5-pin MIDI interface can only send to it.");
        row (routeBox, "Direct to port: the plugin opens the MIDI port itself. DAW MIDI output: the messages leave through this plugin's MIDI output, route it in your DAW. Both sends to both.");
        row (chABox, "Must equal MIDI Channel A in the MX400 System menu.");
        row (chBBox, "Must equal MIDI Channel B in the MX400 System menu (Dual Stereo only).");
        row (rateBox, "How fast messages leave. Normal is safe for DIN MIDI.");
        for (int i = 1; i <= 16; ++i) { chABox.addItem (String (i), i); chBBox.addItem (String (i), i); }
        routeBox.addItem ("Direct to port", 1); routeBox.addItem ("DAW MIDI output", 2); routeBox.addItem ("Both", 3);
        rateBox.addItem ("Fast", 1); rateBox.addItem ("Normal", 2); rateBox.addItem ("Slow", 3);
        auto tog = [this] (ToggleButton& t, const char* text, const char* tip) { addAndMakeVisible (t); t.setButtonText (text); t.setTooltip (tip); };
        tog (recallT, "Recall on load: put this project's sound on the MX400 when it opens", "Off by default: nothing is sent when a project opens. When on and connected both ways, the project's effects, routing and every knob go to the unit, so it works like any plugin. Over plain MIDI only the controls you have moved are sent.");
        tog (manualT, "Manual mode: only send when I press Send all", "Moving a control changes the plugin only; nothing goes to the unit until you press Send all.");
        tog (thruT, "Pass DAW MIDI through", "Lets MIDI from the DAW pass through this plugin's MIDI output.");
        tog (hintsT, "Show hints (info bubbles)", "Hover a control for about one second to see what it does.");
        outBox.onChange = [this] { const int i = outBox.getSelectedId() - 2; if (i < 0) proc.chooseOutput ({}, {}); else proc.chooseOutput (proc.outputIds()[i], proc.outputNames()[i]); proc.saveSetup(); onChanged(); };
        inBox.onChange  = [this] { const int i = inBox.getSelectedId() - 2;  if (i < 0) proc.chooseInput ({}, {}); else proc.chooseInput (proc.inputIds()[i], proc.inputNames()[i]); proc.saveSetup(); onChanged(); };
        routeBox.onChange = [this] { proc.setSetting ("route", routeBox.getSelectedId() - 1); };
        chABox.onChange = [this] { proc.setSetting ("chA", chABox.getSelectedId()); };
        chBBox.onChange = [this] { proc.setSetting ("chB", chBBox.getSelectedId()); };
        rateBox.onChange = [this] { proc.setSetting ("rate", rateBox.getSelectedId() - 1); };
        recallT.onClick = [this] { proc.setSetting ("recallOnLoad", recallT.getToggleState()); };
        manualT.onClick = [this] { proc.setSetting ("manual", manualT.getToggleState()); };
        thruT.onClick = [this] { proc.setSetting ("thru", thruT.getToggleState()); };
        hintsT.onClick = [this] { proc.setSetting ("hints", hintsT.getToggleState()); onChanged(); };
        auto btn = [this] (TextButton& b, const char* t, const char* tip) { addAndMakeVisible (b); b.setButtonText (t); b.setTooltip (tip); };
        btn (refreshB, "Refresh ports", "Look for MIDI ports again (after you plug the MX400 in).");
        btn (connectB, "Connect now", "Asks the MX400 who it is over the chosen ports. Changes nothing on the unit.");
        connectB.onClick = [this] { proc.connectUnit(); };
        btn (sendAllB, "Send all touched now", "Sends every control you have moved, in one go. Controls you never touched are not sent.");
        btn (forgetB, "Forget touched", "Clears the list of controls you have touched, so Send all sends nothing until you move something.");
        btn (progB, "Send programs again", "Sends bank select and program change for program A (and B in Dual Stereo).");
        btn (srcB, "Source code", "Opens the GitHub page in your browser. This is also where you check for new versions: the plugin never connects to the internet by itself.");
        btn (donB, "Support on Ko-fi", "Opens ko-fi.com/studio87 in your browser. The plugin is free; this is optional.");
        btn (updB, studio87link::buttonText(), studio87link::tipText());   // opens studio87://open?product=mx400-vst-linux
        btn (ghB, studio87link::githubButtonText(), studio87link::githubTipText());   // the plugin's home page on GitHub
        btn (dbgB, "Export debug info", "Writes a text file with your settings and the last messages sent. Nothing leaves your computer.");
        btn (resetB, "Reset window to 100%", "Back to the default size. Double clicking a wood side does the same.");
        refreshB.onClick = [this] { fillPorts(); };
        sendAllB.onClick = [this] { proc.sendAllTouched(); };
        forgetB.onClick = [this] { proc.clearTouched(); };
        progB.onClick = [this] { proc.resendPrograms(); };
        srcB.onClick = [] { URL ("https://github.com/SpeakingColors/mx400-vst-linux").launchInDefaultBrowser(); };
        donB.onClick = [] { URL ("https://ko-fi.com/studio87").launchInDefaultBrowser(); };
        updB.onClick = [this] { studio87link::openUpdater ("mx400-vst-linux"); };
        ghB.onClick = [] { studio87link::openGitHub ("mx400-vst-linux"); };
        resetB.onClick = std::move (reset100);
        dbgB.onClick = [this]
        {
            auto dir = Mx400Processor::dataDir(); dir.createDirectory();
            auto f = dir.getChildFile ("mx400-debug.txt");
            String s = "MX400 controller debug info\nversion " + String (JucePlugin_VersionString) + "\nsystem " + SystemStats::getOperatingSystemName() + "\n";
            s += "config " + String (proc.getInt ("config", 1)) + "  channels A " + String (proc.getInt ("chA", 1)) + " B " + String (proc.getInt ("chB", 2)) + "  route " + String (proc.getInt ("route", 0)) + "  rate " + String (proc.getInt ("rate", 1)) + "\n";
            s += "output: " + proc.getStr ("outName") + (proc.outputOpen() ? " (open)" : " (closed)") + "\ninput: " + proc.getStr ("inName") + (proc.inputOpen() ? " (open)" : " (closed)") + "\n";
            const auto v = proc.unitView();
            s += "link: " + String (v.online ? "connected" : "off") + "  product " + String (v.product) + "  units " + String (v.units) + "  " + v.status + "\n";
            for (int u = 0; u < v.units && u < 2; ++u) { s += "loaded program " + String (u + 1) + ": " + String (v.current[u]) + "\n"; for (auto& q : v.params[u]) s += "  pos " + String (q.first.first) + "  id " + String (q.first.second) + " = " + String (q.second) + "\n"; }
            s += "messages sent: " + String (proc.sentCount()) + "\ncaptured SysEx: " + String ((int) proc.captures().size()) + "\nlast sent:\n";
            for (auto& l : proc.lastSent()) s += "  " + String (l) + "\n";
            f.replaceWithText (s); f.revealToUser();
        };
        addAndMakeVisible (monitor); monitor.setMultiLine (true); monitor.setReadOnly (true); monitor.setScrollbarsShown (false); monitor.setFont (textFont (Font::getDefaultMonospacedFontName(), 11.5f, Font::plain));
        monitor.setTooltip ("The last messages the plugin sent to the MX400, newest at the bottom.");
        for (int i = 0; i < 9; ++i) { raws.add (new KnobCell (p)); addChildComponent (raws[i]); }
        fillPorts(); sync();
    }
    // the few controls the MX400 only knows by raw MIDI value: the front panel knobs, and effect and routing choice without the two-way link
    void rebuildRaw (int program)
    {
        const auto& m = proc.mapForProgram (program); int n = 0; for (auto* k : raws) k->unbind();
        for (int slot = 0; slot < 2; ++slot) { const int e = program * 2 + slot + 1; if (! proc.effectExists (e)) continue; for (auto& c : controlsFor (m, 0, slot)) if (c.fixed && c.key != "routing" && (c.key != "effectType" || ! proc.canReach (program)) && n < raws.size()) raws[n++]->bind (String (c.label) + " (" + String (e) + ")", "e" + String (e) + "_" + paramKey (c.key), tipFor (c, m)); }
        if (! proc.canReach (program) && n < raws.size()) raws[n]->bind ("Routing", program == 0 ? "a_routing" : "b_routing", "Routing, MIDI CC 28, raw value. The manual does not print which value is which routing.");
        resized();
    }
    void fillPorts()
    {
        outBox.clear (dontSendNotification); inBox.clear (dontSendNotification);
        outBox.addItem ("(none)", 1); inBox.addItem ("(none)", 1);
        int i = 2; for (auto& n : proc.outputNames()) outBox.addItem (n, i++);
        i = 2; for (auto& n : proc.inputNames()) inBox.addItem (n, i++);
        const auto on = proc.getStr ("outName"), in = proc.getStr ("inName");
        outBox.setSelectedId (on.isEmpty() ? 1 : (proc.outputNames().indexOf (on) + 2 > 1 ? proc.outputNames().indexOf (on) + 2 : 1), dontSendNotification);
        inBox.setSelectedId (in.isEmpty() ? 1 : (proc.inputNames().indexOf (in) + 2 > 1 ? proc.inputNames().indexOf (in) + 2 : 1), dontSendNotification);
    }
    void sync()
    {
        routeBox.setSelectedId (proc.getInt ("route", 0) + 1, dontSendNotification);
        chABox.setSelectedId (proc.getInt ("chA", 1), dontSendNotification); chBBox.setSelectedId (proc.getInt ("chB", 2), dontSendNotification);
        rateBox.setSelectedId (proc.getInt ("rate", 1) + 1, dontSendNotification);
        recallT.setToggleState (proc.getBool ("recallOnLoad", false), dontSendNotification);
        manualT.setToggleState (proc.getBool ("manual", false), dontSendNotification);
        thruT.setToggleState (proc.getBool ("thru", true), dontSendNotification);
        hintsT.setToggleState (proc.getBool ("hints", true), dontSendNotification);
    }
    void tick()
    {
        if (! isVisible()) return;
        for (auto* k : raws) if (k->isVisible()) k->tick();
        String s; for (auto& l : proc.lastSent()) s += String (l) + "\n";
        if (s != lastText) { lastText = s; monitor.setText (s, dontSendNotification); monitor.moveCaretToEnd(); }
    }
    void resized() override
    {
        auto r = getLocalBounds();
        midiBox = r.removeFromLeft (900).withHeight (470);
        auto m = midiBox.reduced (16, 8); m.removeFromTop (32);
        auto rowOf = [&m] (Component& c, int w = 360) { auto rr = m.removeFromTop (34); rr.removeFromLeft (220); c.setBounds (rr.removeFromLeft (w).reduced (0, 2)); };
        rowOf (outBox, 490); rowOf (inBox, 490); rowOf (routeBox, 240); rowOf (chABox, 90); rowOf (chBBox, 90); rowOf (rateBox, 150);
        refreshB.setBounds (midiBox.getRight() - 16 - 140, midiBox.getY() + 8 + 32 + 2, 140, 30);
        connectB.setBounds (refreshB.getBounds().translated (0, 34));
        recallT.setBounds (m.removeFromTop (32).reduced (0, 2)); manualT.setBounds (m.removeFromTop (32).reduced (0, 2)); thruT.setBounds (m.removeFromTop (32).reduced (0, 2)); hintsT.setBounds (m.removeFromTop (32).reduced (0, 2));
        r.removeFromLeft (16);
        actBox = r.removeFromTop (470);
        auto a = actBox.reduced (16, 8); a.removeFromTop (32);
        sendAllB.setBounds (a.removeFromTop (34).reduced (0, 2)); forgetB.setBounds (a.removeFromTop (34).reduced (0, 2)); progB.setBounds (a.removeFromTop (34).reduced (0, 2)); a.removeFromTop (8);
        monitor.setBounds (a);
        r.removeFromTop (0);
        auto bottom = getLocalBounds().withTrimmedTop (486);
        aboutBox = bottom.removeFromTop (158);
        auto b = aboutBox.reduced (16, 8); b.removeFromTop (30 + 48);
        auto bb = b.removeFromTop (34);
        srcB.setBounds (bb.removeFromLeft (130)); bb.removeFromLeft (8); donB.setBounds (bb.removeFromLeft (150)); bb.removeFromLeft (8); updB.setBounds (bb.removeFromLeft (230)); bb.removeFromLeft (8); ghB.setBounds (bb.removeFromLeft (150)); bb.removeFromLeft (8); dbgB.setBounds (bb.removeFromLeft (170)); bb.removeFromLeft (8); resetB.setBounds (bb.removeFromLeft (190));
        rawBox = getLocalBounds().withTrimmedTop (486 + 158 + 12); auto k = rawBox.reduced (16, 0).withTrimmedTop (38); for (auto* c : raws) c->setBounds (k.removeFromLeft (110).withHeight (88));
    }
    void paint (Graphics& g) override
    {
        panelBox (g, midiBox, "MIDI and sending"); panelBox (g, actBox, "Actions and monitor"); panelBox (g, aboutBox, "About"); panelBox (g, rawBox, "Raw MIDI controls: front panel knobs, and what only MIDI can choose");
        g.setColour (C::muted()); g.setFont (textFont (13.0f));
        const char* labels[] = { "Output to MX400", "Input from MX400", "Output route", "MIDI channel A", "MIDI channel B", "Send rate" };
        for (int i = 0; i < 6; ++i) g.drawText (labels[i], midiBox.getX() + 16, midiBox.getY() + 8 + 32 + i * 34, 210, 34, Justification::centredLeft);
        g.setColour (C::text()); g.setFont (textFont (13.0f));
        g.drawFittedText ("MX400 Controller " + String (JucePlugin_VersionString) + ", part of the Studio 87 cat plugins. Free and open source (AGPL-3.0-or-later).\n"
                          "Not affiliated with or endorsed by the maker of the MX400. The device name is used for compatibility only. No manufacturer logos or files are included.",
                          Rectangle<int> (aboutBox.getX() + 16, aboutBox.getY() + 40, aboutBox.getWidth() - 32, 56), Justification::topLeft, 4);
    }
private:
    Mx400Processor& proc; std::function<void()> onChanged;
    ComboBox outBox, inBox, routeBox, chABox, chBBox, rateBox;
    ToggleButton recallT, manualT, thruT, hintsT;
    TextButton refreshB, connectB, sendAllB, forgetB, progB, srcB, donB, updB, ghB, dbgB, resetB;
    TextEditor monitor; String lastText;
    Rectangle<int> midiBox, actBox, aboutBox, rawBox; OwnedArray<KnobCell> raws;
};

// ---- the whole window (design size 1500 x 940, scaled) ----------------------------------------
class Content : public Component
{
public:
    Content (Mx400Processor& p, std::function<void()> reset100)
        : proc (p), onReset (reset100),
          progA (p, 0), progB (p, 1),
          io (p), duck (p), depth (p),
          routing (p, [this] { rebuildAll(); }),
          library (p),
          settings (p, [this] { rebuildAll(); }, reset100),
          gate (*this)
    {
        look = std::make_unique<Look>(); setLookAndFeel (look.get());
        for (int i = 0; i < 3; ++i)
        {
            auto& b = cfgBtn[i]; addAndMakeVisible (b); b.setRadioGroupId (94); b.setClickingTogglesState (true);
            b.setButtonText (i == 0 ? "Stereo" : i == 1 ? "Dual Stereo" : "Surround");
            b.setTooltip ("Which configuration the MX400 is running. Set it on the unit (System menu); this selects the matching CC map. It does not change the unit.");
            b.onClick = [this, i] { proc.setSetting ("config", i); rebuildAll(); };
        }
        addAndMakeVisible (progA); addAndMakeVisible (progB);
        progA.onEdit = [this] { if (routing.current != 0) { routing.current = 0; rebuildAll(); } }; progB.onEdit = [this] { if (routing.current != 1) { routing.current = 1; rebuildAll(); } };
        const char* names[] = { "PANEL", "LIBRARY", "SURROUND", "SETTINGS" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = tabBtn[i]; addAndMakeVisible (b); b.setRadioGroupId (95); b.setClickingTogglesState (true); b.setButtonText (names[i]);
            b.onClick = [this, i] { showPage (i); };
        }
        addAndMakeVisible (sendAll); sendAll.setButtonText ("SEND ALL");
        sendAll.setTooltip ("Sends every control you have moved to the MX400 in one go. Nothing is sent automatically when a project loads.");
        sendAll.onClick = [this] { proc.sendAllTouched(); };
        addAndMakeVisible (gearB); gearB.setButtonText ("Settings"); gearB.onClick = [this] { showPage (3); };
        addAndMakeVisible (resetB); resetB.setButtonText ("100%"); resetB.onClick = [this] { onReset(); };
        resetB.setTooltip ("Back to the default size. Double clicking a wood side does the same.");
        addAndMakeVisible (infoB); infoB.setButtonText ("i");
        infoB.setTooltip ("What this plugin does.");
        infoB.onClick = [this]
        {
            auto l = std::make_unique<Label>();
            l->setText ("MX400 Controller\n\nControls the Lexicon MX400 from your DAW.\n\n"
                        "With the MX400's USB cable connected it works both ways: it reads the loaded program and all names, follows the front panel, makes and restores backups, and stores and renames programs.\n\n"
                        "Through a 5-pin MIDI cable it can only send, because the unit has no MIDI OUT. No setting is sent when a project loads, unless you switch on Recall.\n\n"
                        "Audio: use your DAW's hardware insert, or Direct I/O to use the MX400 like a plugin on a return track. The reverb itself is always the hardware.", dontSendNotification);
            l->setJustificationType (Justification::topLeft); l->setColour (Label::textColourId, C::text()); l->setColour (Label::backgroundColourId, Colour (0xff1c1c4a));
            l->setSize (460, 280);
            CallOutBox::launchAsynchronously (std::move (l), infoB.getScreenBounds(), nullptr);
        };

        effects.add (new EffectPanel (p, 1, false)); effects.add (new EffectPanel (p, 2, false));
        effects.add (new EffectPanel (p, 3, false)); effects.add (new EffectPanel (p, 4, false));
        for (auto* e : effects) addChildComponent (e);
        surroundFx = std::make_unique<EffectPanel> (p, 1, true);
        addChildComponent (surroundFx.get());
        addChildComponent (io); addChildComponent (duck); addChildComponent (depth); addChildComponent (routing); addChildComponent (library); addChildComponent (settings);

        gate.onFrame = [this]
        {
            for (auto* e : effects) e->tick();
            surroundFx->tick(); routing.tick(); duck.tick(); depth.tick();
            if (const int n = proc.uiRevision(); n != seenRev) { seenRev = n; rebuildAll(); library.refresh(); library.repaint(); io.refresh(); progA.repaint(); progB.repaint(); }
            settings.tick(); repaint (statusArea);
            if (library.isShowing()) library.refresh();
        };
        if (proc.pickPortsByName()) settings.fillPorts();
        gate.start (20);
        rebuildAll();
        showPage (0);
        setSize (Mx400Editor::kW, Mx400Editor::kH);
    }
    ~Content() override { gate.stop(); setLookAndFeel (nullptr); }

    void rebuildAll()
    {
        const int c = proc.getInt ("config", 1);
        for (int i = 0; i < 3; ++i) cfgBtn[i].setToggleState (i == c, dontSendNotification);
        routing.rebuild();
        const int cur = routing.current;
        for (auto* e : effects)
        {
            const bool mine = (cur == 0) ? (e->program() == 0) : (e->program() == 1);
            if (mine || c != 1) { e->rebuild(); if (c != 1 && e->program() == 1) e->setVisible (false); }
            else e->setVisible (false);
        }
        if (c == 1 && cur == 1) { effects[2]->rebuild(); effects[3]->rebuild(); effects[0]->setVisible (false); effects[1]->setVisible (false); }
        if (c == 2) { effects[0]->setVisible (false); effects[1]->setVisible (false); }
        surroundFx->rebuild();
        progB.setVisible (c == 1); progA.dual = progB.dual = c == 1; progA.editing = cur == 0; progB.editing = cur == 1; progA.repaint(); progB.repaint();
        library.setDual (c == 1);
        settings.sync(); settings.rebuildRaw (cur); io.refresh(); depth.repaint();
        showPage (page);
    }
    void showPage (int p)
    {
        page = p;
        for (int i = 0; i < 4; ++i) tabBtn[i].setToggleState (i == p, dontSendNotification);
        const int c = proc.getInt ("config", 1);
        const bool panelPage = p == 0 || p == 2;                    // the Surround tab is the same panel with the surround picture
        routing.setVisible (panelPage && (p == 0 || c == 2)); io.setVisible (panelPage); duck.setVisible (panelPage); depth.setVisible (panelPage);
        const int cur = routing.current;
        for (size_t i = 0; i < (size_t) effects.size(); ++i)
        {
            auto* e = effects[(int) i];
            bool want = panelPage;
            if (c == 2 || p == 2) want = false;
            if (c == 1 && ((cur == 0) != (e->program() == 0))) want = false;
            if (want) e->rebuild(); else e->setVisible (false);
        }
        if (panelPage && c == 2) surroundFx->rebuild(); else if (p == 2) surroundFx->rebuild(); else surroundFx->setVisible (false);
        library.setVisible (p == 1); settings.setVisible (p == 3);
        resized (); repaint();
    }

    void resized() override
    {
        constexpr int cheek = 34;
        auto r = getLocalBounds().reduced (cheek + 20, 0);
        auto head = r.removeFromTop (70).withTrimmedTop (18).withHeight (50);
        headArea = head;
        auto h = head.reduced (10, 8);
        h.removeFromLeft (190);
        auto cfgR = h.removeFromLeft (250);
        for (int i = 0; i < 3; ++i) cfgBtn[i].setBounds (cfgR.removeFromLeft (cfgR.getWidth() / (3 - i)));
        h.removeFromLeft (14);
        auto right = h.removeFromRight (262);
        resetB.setBounds (right.removeFromRight (56).reduced (0, 2)); right.removeFromRight (4); infoB.setBounds (right.removeFromRight (34).reduced (0, 2)); right.removeFromRight (4); gearB.setBounds (right.removeFromRight (80).reduced (0, 2)); right.removeFromRight (4); sendAll.setBounds (right.removeFromRight (90).reduced (0, 2));
        h.removeFromRight (14);
        const int bw = (h.getWidth() - 16) / 2;
        progA.setBounds (h.removeFromLeft (bw)); h.removeFromLeft (16); progB.setBounds (h.removeFromLeft (bw));
        r.removeFromTop (14);
        auto tabs = r.removeFromTop (32); tabArea = tabs;
        statusArea = tabs.removeFromRight (420).withTrimmedTop (0);
        for (int i = 0; i < 4; ++i) { tabBtn[i].setBounds (tabs.removeFromLeft (i == 2 ? 108 : 100)); tabs.removeFromLeft (8); }
        r.removeFromTop (14);
        auto area = r.removeFromTop (790);
        pageArea = area;
        auto a = area; auto row1 = a.removeFromTop (340); a.removeFromTop (12); auto row2 = a.removeFromTop (278); a.removeFromTop (12); auto row3 = a;
        routing.setBounds (row1.removeFromLeft (326)); row1.removeFromLeft (12);
        io.setBounds (row2.removeFromRight (384)); row2.removeFromRight (12); depth.setBounds (row3.removeFromRight (384)); row3.removeFromRight (12);
        const bool two = proc.config() != Config::Surround && (page == 2 || proc.effectExists (routing.current * 2 + 2));      // no second effect: the ducker gets its place
        duck.setBounds (two ? row3 : row3.getUnion (row2));
        for (int i = 0; i < effects.size(); ++i) effects[i]->setBounds (i % 2 == 0 ? row1 : row2);
        surroundFx->setBounds (row1);
        library.setBounds (area); settings.setBounds (area);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (C::page());
        catui::drawWoodCheeks (g, getLocalBounds(), 34);
        g.setColour (C::panel()); g.fillRoundedRectangle (headArea.toFloat(), 6.0f);
        g.setColour (Colour (0xff3d4278)); g.drawRoundedRectangle (headArea.toFloat().reduced (0.5f), 6.0f, 1.0f);
        drawStudioCat (g, Rectangle<float> ((float) headArea.getX() + 14, (float) headArea.getY() + 6, 44, 38));
        g.setColour (C::text()); g.setFont (textFont (24.0f, Font::bold)); g.drawText ("MX400", headArea.getX() + 66, headArea.getY() + 4, 120, 28, Justification::centredLeft);
        g.setColour (C::muted()); g.setFont (textFont (10.0f)); g.drawText ("CONTROLLER", headArea.getX() + 67, headArea.getY() + 30, 120, 14, Justification::centredLeft);
        // status: MIDI out / in
        auto st = statusArea;
        auto dot = [&g, &st] (bool ok, const String& t, Colour on) { g.setColour (ok ? on : C::amber()); g.fillEllipse ((float) st.getX(), (float) st.getY() + 4, 8.0f, 8.0f); g.setColour (C::muted()); g.setFont (textFont (11.0f)); g.drawText (t, st.getX() + 12, st.getY(), st.getWidth() - 12, 16, Justification::centredLeft, true); st.translate (0, 16); };
        const bool dm = proc.getInt ("route", 0) != Mx400Processor::HostOut;
        dot (dm ? proc.outputOpen() : true, dm ? (proc.outputOpen() ? "MIDI out: " + proc.getStr ("outName") : "MIDI out: no port chosen") : "MIDI out: DAW output", C::mint());
        const auto uv = proc.unitView();
        const char* mode = uv.product == 2 ? "Dual Stereo" : uv.product == 4 ? "Surround" : "Stereo";
        dot (uv.online, uv.online ? "MX400 connected both ways, " + String (mode) + (uv.current[0].empty() ? String() : ": " + String (uv.current[0])) : proc.inputOpen() ? (uv.status.isEmpty() ? String ("MX400: looking...") : uv.status) : String ("One way: no USB port chosen for the MX400"), C::mint());
        if (page == 2 && proc.config() != Config::Surround) paintSurroundPage (g);
    }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (e.x < 34 || e.x > getWidth() - 34) onReset();
    }
    void hintsChanged() { }
    int page = 0;
private:
    void paintSurroundPage (Graphics& g)
    {
        const auto a = routing.getBounds(); panelBox (g, a, "Surround mode");
        g.setColour (C::text()); g.setFont (textFont (13.0f));
        g.drawFittedText ("The MX400 is not in Surround now. Set it on the unit (System > System Config), then choose Surround at the top.\n\n"
                          "The unit has four surround outputs (L, R, Ls, Rs), one Surround Hall, and separate front and rear mix. It has no centre, LFE or trims per channel.",
                          a.reduced (13, 44), Justification::topLeft, 14);
    }
    Mx400Processor& proc; std::function<void()> onReset;
    std::unique_ptr<Look> look;
    ProgramBox progA, progB;
    TextButton cfgBtn[3], tabBtn[4], sendAll, gearB, resetB, infoB;
    OwnedArray<EffectPanel> effects;
    std::unique_ptr<EffectPanel> surroundFx;
    IoPanel io; DuckPanel duck; DepthPanel depth;
    RoutingPanel routing; LibraryPage library; SettingsPage settings;
    Rectangle<int> headArea, statusArea, tabArea, pageArea;
    int seenRev = -1;
    catui::RenderGate gate;
};
}

// ---- editor: scaled content, eight resize handles, wood double click ------------------------------
Mx400Editor::Mx400Editor (Mx400Processor& p) : AudioProcessorEditor (&p), proc (p)
{
    content = std::make_unique<mxui::Content> (p, [this] { resetTo100(); });
    addAndMakeVisible (*content);
    constrainer.setFixedAspectRatio ((double) kW / kH);
    constrainer.setSizeLimits (kW / 2, kH / 2, kW * 2, kH * 2);
    setConstrainer (&constrainer);
    border = std::make_unique<ResizableBorderComponent> (this, &constrainer);
    border->setBorderThickness (BorderSize<int> (10));
    addAndMakeVisible (*border);
    setResizable (true, false);
    int w = (int) proc.apvts.state.getProperty ("winW", 0), most = 0;                       // as it was left
    for (auto& d : Desktop::getInstance().getDisplays().displays) most = jmax (most, d.totalArea.getWidth());
    if (most > kW / 2) w = jmin (w, most);
    w = w < kW / 2 ? kW : jmin (w, kW * 2);
    setSize (w, roundToInt (w * (double) kH / kW)); shownWidth = getWidth();
    tooltips.setMillisecondsBeforeTipAppears (proc.getBool ("hints", true) ? 900 : 100000000);
}

Mx400Editor::~Mx400Editor() { if (getWidth() != shownWidth) proc.keepWidth (getWidth()); content.reset(); }
void Mx400Editor::paint (Graphics& g) { g.fillAll (juce::Colour (0xff161638)); }
void Mx400Editor::resized()
{
    const float s = (float) getWidth() / (float) kW;
    content->setBounds (0, 0, kW, kH);
    content->setTransform (AffineTransform::scale (s));
    border->setBounds (getLocalBounds());
    tooltips.setMillisecondsBeforeTipAppears (proc.getBool ("hints", true) ? 900 : 100000000);
}
void Mx400Editor::resetTo100() { setSize (kW, kH); }
void Mx400Editor::showPage (int page) { content->showPage (page); }
void Mx400Editor::rebuildAll() { content->rebuildAll(); }
