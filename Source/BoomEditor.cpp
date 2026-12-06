#include "BoomEditor.h"

using namespace juce;
using namespace boomui;

namespace
{
    constexpr int W = 1080, H = 640;
    using Unit = Knob::Unit;

    /** Tooltip-Schlüssel eines Reglers (Texte in Strings.cpp), leer = kein Tooltip. */
    String tooltipKeyFor (const String& id)
    {
        static const std::map<String, const char*> keys {
            { "punch", "tip.punch" }, { "boost", "tip.boost" }, { "boostHz", "tip.boostHz" }, { "sub", "tip.sub" },
            { "body", "tip.body" }, { "heat", "tip.heat" }, { "sizzle", "tip.sizzle" }, { "width", "tip.width" },
            { "widthHz", "tip.widthHz" }, { "clip", "tip.clip" }, { "ceiling", "tip.ceiling" },
            { "magnitude", "tip.magnitude" }, { "mix", "tip.mix" }, { "input", "tip.input" }, { "output", "tip.output" },
        };
        const auto it = keys.find (id);
        return it != keys.end() ? String (it->second) : String();
    }

    Path roundRect (Rectangle<float> r, float radius) { Path p; p.addRoundedRectangle (r, radius); return p; }

    ColourGradient vertical (Rectangle<float> r, std::initializer_list<std::pair<double, Colour>> stops)
    {
        ColourGradient g (stops.begin()->second, r.getX(), r.getY(), (stops.end() - 1)->second, r.getX(), r.getBottom(), false);
        for (auto& s : stops)
            if (s.first > 0.0 && s.first < 1.0)
                g.addColour (s.first, s.second);
        return g;
    }

    /** Text oben links an (x, y) mit CSS-Zeilenhöhe. */
    void label (Graphics& g, const String& s, const Font& f, Colour c, float x, float y, float lineHeight,
                float width = 300.0f, Justification j = Justification::centredLeft, Colour shadow = Colours::transparentBlack)
    {
        boomui::text (g, s, f, c, { x, y, width, lineHeight }, j, shadow);
    }

    void screw (Graphics& g, float x, float y, float rotation)
    {
        const Rectangle<float> r (x, y, 14.0f, 14.0f);
        g.setColour (Colours::black.withAlpha (0.25f));                    // 1 2 2 schwarz
        g.fillEllipse (r.translated (1.0f, 2.0f).expanded (0.5f));
        g.setColour (Colours::white.withAlpha (0.85f));                    // 0 1 1 weiß
        g.fillEllipse (r.translated (0.0f, 1.0f).expanded (0.3f));
        g.setColour (Colours::black.withAlpha (0.28f));                    // Ring 1 px
        g.fillEllipse (r.expanded (1.0f));
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addEllipse (r);
        g.reduceClipRegion (clip);
        g.drawImageTransformed (assets().screw,
                                AffineTransform::scale (14.0f / (float) assets().screw.getWidth())
                                    .rotated (rotation * MathConstants<float>::pi / 180.0f, 7.0f, 7.0f)
                                    .translated (x, y));
    }

    void sectionPanel (Graphics& g, Rectangle<float> r, const String& tag)
    {
        const auto p = roundRect (r, 8.0f);
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillPath (p, AffineTransform::translation (0.0f, 1.0f));
        g.setGradientFill (vertical (r, { { 0.0, Colours::white.withAlpha (0.025f) }, { 1.0, Colours::black.withAlpha (0.18f) } }));
        g.fillPath (p);
        innerShadow (g, roundRect (r.reduced (1.0f), 7.0f), Colours::white.withAlpha (0.04f), 0.0f, { 0.0f, 1.0f });
        g.setColour (Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (r.reduced (0.5f), 7.5f, 1.0f);

        const auto f = barlow (12.0f, true, 3.0f);
        const float tw = GlyphArrangement::getStringWidth (f, tag) + 24.0f;
        const Rectangle<float> t (r.getX() + 15.0f, r.getY() - 9.0f, tw, 18.0f);
        const auto tp = roundRect (t, 3.0f);
        outerShadow (g, tp, Colours::black.withAlpha (0.75f), 2.0f, { 0.0f, 1.0f });
        g.setGradientFill (vertical (t, { { 0.0, Colour (0xfff4f2ec) }, { 1.0, Colour (0xffd4d0c4) } }));
        g.fillPath (tp);
        innerShadow (g, tp, Colours::white, 0.0f, { 0.0f, 1.0f });
        boomui::text (g, tag, f, Colour (0xff1a1b1d), t.withTrimmedLeft (12.0f), Justification::centredLeft);
    }
}

//==============================================================================
BoomEditor::BoomEditor (BoomProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&look);
    setOpaque (true);

    const auto OR = col::orange, AM = col::amber, IV = col::ivory;

    // Modul-Titel (Streifen + Name)
    const std::vector<std::tuple<const char*, const char*, Colour, int, int>> moduleDefs {
        { "punch", "PUNCH", OR, 62, 104 },  { "boost", "BOOST", OR, 228, 104 },
        { "sub", "SUB", OR, 62, 248 },      { "body", "BODY", OR, 228, 248 },
        { "heat", "HEAT", AM, 696, 104 },   { "sizzle", "SIZZLE", AM, 862, 104 },
        { "width", "WIDTH", AM, 696, 248 }, { "clip", "CLIP", AM, 862, 248 } };
    for (auto& [id, title, c, x, y] : moduleDefs)
    {
        Module m { id, c, std::make_unique<ModuleTitle> (title, c) };
        m.title->setBounds (x - 8, y - 8, 168, 44);
        addAndMakeVisible (*m.title);
        modules.push_back (std::move (m));
    }

    // Module: großer Regler bei (x - 8, y + 34), Mini-Regler bei (x + 104, y - 4)
    knob ("punch", 56, OR, 54, 138, {}, "Punch", Unit::percent01, false, "punch");
    knob ("boost", 56, OR, 220, 138, {}, "Boost", Unit::percent01, false, "boost");
    knob ("boostHz", 26, OR, 332, 100, "FREQ", "Boost Freq", Unit::hz, false, "boost");
    knob ("sub", 56, OR, 54, 282, {}, "Sub", Unit::percent01, false, "sub");
    knob ("body", 56, OR, 220, 282, {}, "Body", Unit::percent01, false, "body");
    knob ("heat", 56, AM, 688, 138, {}, "Heat", Unit::percent01, false, "heat");
    knob ("sizzle", 56, AM, 854, 138, {}, "Sizzle", Unit::percent01, false, "sizzle");
    knob ("width", 56, AM, 688, 282, {}, "Width", Unit::percent, true, "width");
    knob ("widthHz", 26, AM, 800, 244, "MONO HZ", "Bass-Mono", Unit::hz, false, "width");
    knob ("clip", 56, AM, 854, 282, {}, "Clip", Unit::percent01, false, "clip");
    knob ("ceiling", 26, AM, 966, 244, "CEIL", "Ceiling", Unit::db, false, "clip");

    modes ("boostMode", { { "Kick 1", 0 }, { "Kick 2", 1 }, { "808", 2 }, { "Sub", 3 } }, OR, 320, 164, "boost");
    modes ("subOct", { { "1:1", 0 }, { "label.octDown", 1 } }, OR, 154, 282, "sub");
    modes ("heatMode", { { "Tube", 0 }, { "Tape", 1 }, { "Fuzz", 2 }, { "Fold", 3 } }, AM, 788, 142, "heat");
    modes ("sizzleMode", { { "Air", 0 }, { "Grit", 1 }, { "Crisp", 2 } }, AM, 954, 150, "sizzle");
    modes ("bassMono", { { "Mono", 1 }, { "Stereo", 0 } }, AM, 788, 325, "width");
    modes ("clipMode", { { "Soft", 0 }, { "Hard", 1 } }, AM, 954, 318, "clip");

    subLcd.setBounds (154, 347, 80, 21);
    bodyLcd.setBounds (320, 300, 80, 21);
    addAndMakeVisible (subLcd);
    addAndMakeVisible (bodyLcd);

    // Mitte
    matrix.setBounds (414, 116, 252, 129);
    addAndMakeVisible (matrix);
    knob ("magnitude", 88, OR, 472, 246, {}, "Magnitude", Unit::percent01, false, "bypass");

    // Filter, EQ, Master
    knob ("hpHz", 40, IV, 38, 531, "HP", "HP", Unit::hz, false, "filter");
    knob ("lpHz", 40, IV, 127, 531, "LP", "LP", Unit::hz, false, "filter");
    knob ("tilt", 40, IV, 216, 531, "TILT", "Tilt", Unit::db, true, "filter");
    knob ("lowDb", 40, IV, 320, 531, "LOW", "EQ Low", Unit::db, true, "eq");
    knob ("lowHz", 40, IV, 388, 531, "LOW HZ", "Low Freq", Unit::hz, false, "eq");
    knob ("midDb", 40, IV, 455, 531, "MID", "EQ Mid", Unit::db, true, "eq");
    knob ("midHz", 40, IV, 523, 531, "MID HZ", "Mid Freq", Unit::hz, false, "eq");
    knob ("highDb", 40, IV, 591, 531, "HIGH", "EQ High", Unit::db, true, "eq");
    knob ("highHz", 40, IV, 658, 531, "HIGH HZ", "High Freq", Unit::hz, false, "eq");
    knob ("input", 40, OR, 749, 531, "INPUT", "Input", Unit::db, true);
    knob ("output", 40, OR, 821, 531, "OUTPUT", "Output", Unit::db, true);
    knob ("mix", 40, OR, 893, 531, "MIX", "Mix", Unit::percent01);
    modes ("style", { { "Tight", 0 }, { "Fat", 1 } }, OR, 977, 549, {}, 3);

    // Tastenleiste: 12 gleich breite Spalten in (16, 400, 1048, 86)
    const std::vector<std::tuple<const char*, ModulePad::Group, String>> padDefs {
        { "punchOn", ModulePad::Group::orange, "Punch" },   { "boostOn", ModulePad::Group::orange, "Boost" },
        { "subOn", ModulePad::Group::orange, "Sub" },       { "bodyOn", ModulePad::Group::orange, "Body" },
        { "heatOn", ModulePad::Group::amber, "Heat" },      { "sizzleOn", ModulePad::Group::amber, "Sizzle" },
        { "widthOn", ModulePad::Group::amber, "Width" },    { "clipOn", ModulePad::Group::amber, "Clip" },
        { "filterOn", ModulePad::Group::ivory, "Filter" },  { "eqOn", ModulePad::Group::ivory, "EQ" },
        { "invert", ModulePad::Group::ivory, String (CharPointer_UTF8 ("\xc3\x98 Phase")) },
        { "autoGain", ModulePad::Group::ivory, "Auto-Gain" } };
    for (size_t i = 0; i < padDefs.size(); ++i)
    {
        auto& [id, group, text] = padDefs[i];
        auto* pad = pads.add (new ModulePad (processor.params, id, group, text));
        const int x0 = 16 + roundToInt ((float) i * 1048.0f / 12.0f), x1 = 16 + roundToInt ((float) (i + 1) * 1048.0f / 12.0f);
        pad->setBounds (x0, 400, x1 - x0, 80);
        addAndMakeVisible (pad);
    }

    // Meter, Display, Bypass
    inMeter.setBounds (14, 104, 34, 277);
    outMeter.setBounds (1032, 104, 34, 277);
    addAndMakeVisible (inMeter);
    addAndMakeVisible (outMeter);
    display.setBounds (466, 15, 384, 68);
    addAndMakeVisible (display);
    bypass.setBounds (964, 5, 92, 62);
    addAndMakeVisible (bypass);

    dimOverlay.setBounds (0, 94, W, H - 94);
    addChildComponent (dimOverlay);

    setSize (W, H);
    lastTickMs = Time::getMillisecondCounterHiRes();
    lastHitCount = processor.getHitCount();
    timerCallback();
    startTimerHz (30);
}

BoomEditor::~BoomEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

Knob& BoomEditor::knob (const String& id, int size, Colour c, int x, int y, const String& labelText,
                        const String& displayName, Unit unit, bool bipolar, const String& module)
{
    auto* k = knobs.add (new Knob (processor.params, id, size, c, labelText, displayName, unit, bipolar, id == "magnitude"));
    knobModule.push_back (module);
    k->setTopLeftPosition (x - k->xOffset, y);
    if (const auto key = tooltipKeyFor (id); key.isNotEmpty())
        pb::setTooltipKey (*k, key);
    k->onUserChange = [this] (Knob& changed)
    {
        touchedText = (changed.displayName + "  " + changed.valueText()).toUpperCase();
        touchedUntil = Time::getMillisecondCounterHiRes() + 1400.0;
        timerCallback();
    };
    addAndMakeVisible (k);
    return *k;
}

ModeSelector& BoomEditor::modes (const String& id, std::vector<ModeSelector::Entry> entries, Colour c, int x, int y,
                                 const String& module, int gap)
{
    auto* m = modeSelectors.add (new ModeSelector (processor.params, id, std::move (entries), c, gap));
    modeModule.push_back (module);
    m->setTopLeftPosition (x, y);
    addAndMakeVisible (m);
    return *m;
}

//==============================================================================
void BoomEditor::paint (Graphics& g)
{
    background.draw (g, getLocalBounds(), [this] (Graphics& bg) { paintBackground (bg); });
}

void BoomEditor::paintBackground (Graphics& g)
{
    const auto& a = assets();
    const Rectangle<float> all (0.0f, 0.0f, (float) W, (float) H);

    // Gehäuse: Grundverlauf, gesandstrahlte Textur, Randabschattung
    {
        const Point<float> c (W * 0.5f, H * 0.12f);
        const float rx = 1.2f * W * 0.5f * 1.42f, ry = 0.9f * H * 0.5f * 1.42f;
        ColourGradient bg (Colour (0xff2a2c30), c.x, c.y, Colour (0xff121315), c.x + rx, c.y, true);
        bg.addColour (0.55, Colour (0xff1c1d20));
        FillType ft (bg);
        ft.transform = AffineTransform::scale (1.0f, ry / rx, c.x, c.y);
        g.setFillType (ft);
        g.fillRect (all);
    }
    const Rectangle<float> body (0.0f, 92.0f, (float) W, (float) H - 92.0f);
    Path bodyPath;
    bodyPath.addRectangle (body);
    g.setFillType (FillType (a.chassis, AffineTransform::translation (0.0f, 92.0f)));
    g.fillPath (bodyPath);
    innerShadow (g, bodyPath, Colours::black.withAlpha (0.25f), 120.0f, {});
    innerShadow (g, bodyPath, Colours::black.withAlpha (0.35f), 18.0f, { 0.0f, 12.0f });

    // Kopf: gebürstetes Alu
    {
        const Rectangle<float> head (0.0f, 0.0f, (float) W, 92.0f);
        Path hp;
        hp.addRectangle (head);
        outerShadow (g, hp, Colours::black.withAlpha (0.7f), 18.0f, { 0.0f, 8.0f });
        g.setColour (Colour (0xff0b0c0d));
        g.fillRect (0.0f, 92.0f, (float) W, 2.0f);
        g.drawImage (a.alu, head, RectanglePlacement::stretchToFit);
        g.setColour (Colours::white.withAlpha (0.95f));
        g.fillRect (0.0f, 0.0f, (float) W, 1.0f);
        g.setColour (Colour (0xff7b7e82));
        g.fillRect (0.0f, 91.0f, (float) W, 1.0f);
    }

    screw (g, 8.0f, 8.0f, 18.0f);
    screw (g, 1058.0f, 8.0f, -31.0f);
    screw (g, 8.0f, 70.0f, 52.0f);
    screw (g, 1058.0f, 70.0f, 4.0f);

    // Badge mit Faderhaus-Marke (fh-kuerzel-20.svg, auf 26 px skaliert) im Orange-Glühen
    {
        const Rectangle<float> r (34.0f, 27.0f, 48.0f, 38.0f);
        const auto p = roundRect (r, 7.0f);
        g.setColour (Colours::black.withAlpha (0.3f));
        g.fillPath (p, AffineTransform::translation (0.0f, -1.0f));
        g.setColour (Colours::white.withAlpha (0.85f));
        g.fillPath (p, AffineTransform::translation (0.0f, 1.0f));
        g.setGradientFill (vertical (r, { { 0.0, Colour (0xff2c2d30) }, { 1.0, Colour (0xff121315) } }));
        g.fillPath (p);
        innerShadow (g, p, Colours::white.withAlpha (0.16f), 0.0f, { 0.0f, 1.0f });
        innerShadow (g, p, Colours::black.withAlpha (0.6f), 3.0f, { 0.0f, -2.0f });
        Path tp = Drawable::parseSVGPath (
            "M2.5 8.35C2.5 7.88 2.83 7.3 3.23 7.06L9.38 3.37C9.72 3.17 10.28 3.17 10.62 3.37L16.77 7.06C17.17 7.3 17.5 7.88 17.5 8.35"
            "V14.35C17.5 15.26 16.76 16 15.85 16H4.15C3.24 16 2.5 15.26 2.5 14.35ZM7 10.5C6.45 10.5 6 10.95 6 11.5C6 12.05 6.45 12.5 7 12.5"
            "H13C13.55 12.5 14 12.05 14 11.5C14 10.95 13.55 10.5 13 10.5ZM11 17.25V18.5C11 19.05 10.55 19.5 10 19.5C9.45 19.5 9 19.05 9 18.5"
            "V17.25ZM10 0.5C10.55 0.5 11 0.95 11 1.5V2.02L10.81 1.9C10.37 1.61 9.63 1.61 9.19 1.9L9 2.02V1.5C9 0.95 9.45 0.5 10 0.5Z");
        const float markSize = 26.0f;
        tp.applyTransform (AffineTransform::scale (markSize / 20.0f)
                               .translated (r.getCentreX() - markSize * 0.5f, r.getCentreY() - markSize * 0.5f));
        outerShadow (g, tp, Colour (0x8cff781e), 6.0f, {});
        g.setColour (Colour (0xffff8a2a));
        g.fillPath (tp);
    }

    // BOOM: Russo One 60 px, −10° geschert, Chrom-Orange-Verlauf
    {
        const auto f = russo (60.0f, 1.0f);
        const float top = 10.0f, lineH = 72.0f;
        GlyphArrangement ga;
        ga.addLineOfText (f, "BOOM", 94.0f, top + (lineH - (f.getAscent() + f.getDescent())) * 0.5f + f.getAscent());
        Path p;
        ga.createPath (p);
        const float cy = top + lineH * 0.5f;
        p.applyTransform (AffineTransform::translation (0.0f, -cy).sheared (-std::tan (10.0f * MathConstants<float>::pi / 180.0f), 0.0f).translated (0.0f, cy));
        outerShadow (g, p, Colours::black.withAlpha (0.3f), 3.0f, { 0.0f, 3.0f });
        g.setColour (Colours::black.withAlpha (0.35f));
        g.fillPath (p, AffineTransform::translation (0.0f, -1.0f));
        g.setColour (Colours::white.withAlpha (0.85f));
        g.fillPath (p, AffineTransform::translation (0.0f, 1.0f));
        g.setGradientFill (vertical ({ 0.0f, top, 10.0f, lineH },
                                     { { 0.0, Colour (0xffffe0b8) }, { 0.30, Colour (0xffffab5c) }, { 0.52, Colour (0xfff06c12) },
                                       { 0.60, Colour (0xffc24c06) }, { 0.82, Colour (0xffff8f33) }, { 1.0, Colour (0xffffc48a) } }));
        g.fillPath (p);
    }

    // Trennstrich und Untertitel
    g.setColour (Colour (0xff8d9094));
    g.fillRect (282.0f, 24.0f, 1.0f, 46.0f);
    g.setColour (Colour (0xfff7f7f7));
    g.fillRect (283.0f, 24.0f, 1.0f, 46.0f);
    const auto engraveShadow = Colours::white.withAlpha (0.7f);
    label (g, "DRUM + 808", barlow (16.0f, true, 3.0f), col::engrave, 296.0f, 22.0f, 18.0f, 170.0f, Justification::centredLeft, engraveShadow);
    label (g, "ENHANCER", barlow (16.0f, true, 3.0f), col::engrave, 296.0f, 41.0f, 18.0f, 170.0f, Justification::centredLeft, engraveShadow);
    label (g, CharPointer_UTF8 ("RHYTHM PROCESSOR \xc2\xb7 LAT 0"), barlow (10.0f, false, 1.6f), Colour (0xff46494d), 296.0f, 62.0f, 14.0f, 170.0f);

    label (g, "PRESET", barlow (9.0f, true, 3.0f), Colour (0xff3a3d41), 474.0f, 4.0f, 11.0f, 100.0f, Justification::centredLeft, engraveShadow);
    label (g, "BYPASS", barlow (11.0f, true, 2.5f), Colour (0xff2a2b2e), 964.0f, 71.0f, 13.0f, 92.0f, Justification::centred, engraveShadow);

    // Meter-Beschriftung
    label (g, "IN", barlow (11.0f, true, 2.0f), Colour (0xffc9c7c0), 14.0f, 384.0f, 13.0f, 34.0f, Justification::centred);
    label (g, "OUT", barlow (11.0f, true, 2.0f), Colour (0xffc9c7c0), 1032.0f, 384.0f, 13.0f, 34.0f, Justification::centred);

    // Gravierte Trennlinien
    for (float x : { 62.0f, 696.0f })
    {
        g.setColour (Colour (0xff0a0b0c));
        g.fillRect (x, 242.0f, 326.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillRect (x, 243.0f, 326.0f, 1.0f);
    }

    // feste Beschriftungen in den Modulen
    const auto small = barlow (11.0f, false, 1.0f);
    label (g, "TRANSIENT", small, col::textSoft, 152.0f, 156.0f, 14.0f);
    label (g, CharPointer_UTF8 ("FAST \xc2\xb7 TIGHT"), small, col::textSoft, 152.0f, 172.0f, 14.0f);
    label (g, pb::tr ("label.detected"), barlow (9.0f, true, 1.5f), col::textMuted, 154.0f, 334.0f, 11.0f);
    label (g, "MID BELL", small, col::textSoft, 320.0f, 328.0f, 13.0f);
    label (g, "BASS", barlow (9.0f, true, 1.5f), col::textMuted, 788.0f, 312.0f, 11.0f);
    label (g, pb::tr ("label.style"), barlow (9.0f, true, 1.5f), col::textMuted, 977.0f, 535.0f, 11.0f);

    // Mitte
    label (g, "OUTPUT / HITS", barlow (10.0f, true, 3.0f), col::textSoft, 414.0f, 99.0f, 12.0f, 252.0f, Justification::centred);
    label (g, "MAGNITUDE", barlow (15.0f, true, 3.5f), col::text, 440.0f, 382.0f, 18.0f, 200.0f, Justification::centred,
           Colours::black.withAlpha (0.8f));

    // Tastenleiste
    {
        const Rectangle<float> r (16.0f, 400.0f, 1048.0f, 86.0f);
        const auto p = roundRect (r, 8.0f);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.fillPath (p, AffineTransform::translation (0.0f, 1.0f));
        g.setGradientFill (vertical (r, { { 0.0, Colour (0xff0f1012) }, { 1.0, Colour (0xff17181b) } }));
        g.fillPath (p);
        innerShadow (g, p, Colours::black.withAlpha (0.85f), 6.0f, { 0.0f, 2.0f });
        g.setColour (Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), 7.5f, 1.0f);

        const std::pair<float, Colour> bars[] { { 30.0f, col::orange }, { 379.0f, col::amber }, { 728.0f, col::ivory } };
        for (auto& [x, c] : bars)
        {
            g.setColour (c.withAlpha (0.75f));
            g.fillRoundedRectangle (x, 479.0f, x > 700.0f ? 322.0f : 321.0f, 2.0f, 1.0f);
        }
    }

    sectionPanel (g, { 16.0f, 500.0f, 284.0f, 130.0f }, "FILTER");
    sectionPanel (g, { 310.0f, 500.0f, 420.0f, 130.0f }, "EQ");
    sectionPanel (g, { 740.0f, 500.0f, 324.0f, 130.0f }, "MASTER");
}

//==============================================================================
void BoomEditor::languageChanged()
{
    pb::applyLanguage (*this);                                   // Tooltips
    for (auto* pad : pads)
        pad->setTitle (pb::tr ("label.padTitle", pad->getName()));
    for (auto* m : modeSelectors)
        m->repaint();                                            // "-1 OCT" / "-1 OKT"
    background.invalidate();                                     // feste Beschriftungen im Hintergrund
    timerCallback();                                             // Display-Zeile 2
    repaint();
}

//==============================================================================
void BoomEditor::timerCallback()
{
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = (float) jlimit (0.0, 200.0, now - lastTickMs);
    lastTickMs = now;

    const bool bypassed = processor.param ("bypass") > 0.5f;
    const auto isOn = [this] (const String& module) { return processor.param (module + "On") > 0.5f; };

    // Zustände: Modul an/aus, Bypass
    for (auto& m : modules)
        m.title->setOn (isOn (m.id) && ! bypassed);
    for (int i = 0; i < knobs.size(); ++i)
    {
        const auto& mod = knobModule[(size_t) i];
        knobs[i]->setDim (mod.isEmpty() ? false : (mod == "bypass" ? bypassed : (bypassed || ! isOn (mod))));
    }
    for (int i = 0; i < modeSelectors.size(); ++i)
    {
        const auto& mod = modeModule[(size_t) i];
        modeSelectors[i]->setState (mod.isEmpty() || isOn (mod), bypassed);
    }
    for (auto* pad : pads)
        pad->setBypassed (bypassed);
    if (dimOverlay.isVisible() != bypassed)
        dimOverlay.setVisible (bypassed);

    // Frequenzanzeigen
    const auto hzText = [] (float hz) { return hz >= 40.0f ? String (roundToInt (hz)) + " Hz" : String (hz, 1) + " Hz"; };
    const float detected = processor.getDsp().getDetectedHz();
    if (isOn ("sub") && ! bypassed && detected > 0.0f)
        subLcd.setText (hzText (processor.param ("subOct") > 0.5f ? detected * 0.5f : detected));
    else
        subLcd.setText ("-- Hz");
    bodyLcd.setText (isOn ("body") && ! bypassed ? hzText (BoomDsp::bodyHzFor ((int) processor.param ("style"))) : String ("-- Hz"));

    // Pegel
    const float inPeak = processor.getAndResetInputPeak(), outPeak = processor.getAndResetOutputPeak();
    inMeter.push (inPeak, dt);
    outMeter.push (outPeak, dt);

    // LED-Feld: ein 16tel pro Spalte, im Takt des Hosts (läuft er nicht: freies Tempo)
    const double ppq = processor.getHostPpq();
    int step;
    if (ppq >= 0.0)
        step = (int) std::floor (ppq * 4.0) % 16;
    else
    {
        freeRunMs += dt;
        const double stepMs = 60000.0 / processor.getHostBpm() / 4.0;
        step = (int) std::fmod (std::floor (freeRunMs / stepMs), 16.0);
    }
    const uint32_t hits = processor.getHitCount();
    const bool hit = hits != lastHitCount;
    lastHitCount = hits;
    matrix.push (step, outPeak, hit, bypassed);

    // Display
    const int preset = processor.getCurrentProgram();
    String line2;
    if (bypassed)
        line2 = pb::tr ("label.bypassActive");
    else if (now < touchedUntil)
        line2 = touchedText;
    else
        line2 = "MAGNITUDE " + String (roundToInt (processor.param ("magnitude") * 100.0f)) + "%";
    display.setLines (preset, processor.getProgramName (preset), line2);
}
