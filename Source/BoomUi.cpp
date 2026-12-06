#include "BoomUi.h"
#include "BoomAssets.h"
#include "DesignSystem.h"
#include "PbI18n.h"

using namespace juce;

namespace boomui
{
namespace
{
    constexpr float degToRad (float d) { return d * MathConstants<float>::pi / 180.0f; }

    Font makeFont (const Typeface::Ptr& tf, float px, float spacing)
    {
        Font f (FontOptions (tf).withPointHeight (px));
        if (spacing != 0.0f && f.getHeight() > 0.0f)
            f = f.withExtraKerningFactor (spacing / f.getHeight());
        return f;
    }

    Path roundRect (Rectangle<float> r, float radius)
    {
        Path p;
        p.addRoundedRectangle (r, radius);
        return p;
    }

    Path circle (Point<float> c, float radius)
    {
        Path p;
        p.addEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        return p;
    }

    /** Senkrechter Verlauf mit Stopps (Position 0..1, Farbe). */
    ColourGradient vertical (Rectangle<float> r, std::initializer_list<std::pair<double, Colour>> stops)
    {
        ColourGradient g (stops.begin()->second, r.getX(), r.getY(), (stops.end() - 1)->second, r.getX(), r.getBottom(), false);
        for (auto& s : stops)
            if (s.first > 0.0 && s.first < 1.0)
                g.addColour (s.first, s.second);
        return g;
    }

    /** Fester Strich (CSS box-shadow ohne Blur, z. B. "0 1px 0 weiß"): Form versetzt hinter dem Objekt. */
    void hardShadow (Graphics& g, const Path& p, Colour c, Point<float> offset)
    {
        g.setColour (c);
        g.fillPath (p, AffineTransform::translation (offset));
    }

    /** Textur gekachelt in eine Form (Tile-Größe in px). */
    void tiled (Graphics& g, const Path& p, const Image& img, float tile, float opacity, Point<float> origin = {})
    {
        if (img.isNull())
            return;
        g.saveState();
        g.setOpacity (1.0f);
        g.setFillType (FillType (img, AffineTransform::scale (tile / (float) img.getWidth()).translated (origin)));
        g.setOpacity (opacity);
        g.fillPath (p);
        g.restoreState();
    }

    /** Bild gestreckt in eine Form. */
    void stretched (Graphics& g, const Path& clip, const Image& img, Rectangle<float> area, float opacity)
    {
        if (img.isNull())
            return;
        g.saveState();
        g.reduceClipRegion (clip);
        g.setOpacity (opacity);
        g.drawImage (img, area, RectanglePlacement::stretchToFit);
        g.restoreState();
    }

    /** Glühender Text (CSS text-shadow 0 0 blur). */
    void glowText (Graphics& g, const String& s, const Font& f, Point<float> baseline, Colour c,
                   std::initializer_list<std::pair<Colour, float>> glows)
    {
        GlyphArrangement ga;
        ga.addLineOfText (f, s, baseline.x, baseline.y);
        Path p;
        ga.createPath (p);
        for (auto& gl : glows)
            outerShadow (g, p, gl.first, gl.second, {});
        g.setColour (c);
        g.fillPath (p);
    }

    float textWidth (const Font& f, const String& s)
    {
        return GlyphArrangement::getStringWidth (f, s);
    }

    float baselineFor (const Font& f, Rectangle<float> line)
    {
        return line.getY() + (line.getHeight() - (f.getAscent() + f.getDescent())) * 0.5f + f.getAscent();
    }

    /** Leuchtender Fleck um ein Rechteck (billiger Ersatz für box-shadow 0 0 6px, z. B. bei Meter-Segmenten). */
    void softGlow (Graphics& g, Rectangle<float> r, Colour c, float alpha)
    {
        g.setColour (c.withAlpha (alpha * 0.22f));
        g.fillRoundedRectangle (r.expanded (3.0f), 4.0f);
        g.setColour (c.withAlpha (alpha * 0.30f));
        g.fillRoundedRectangle (r.expanded (1.5f), 3.0f);
    }
}

//==============================================================================
Assets::Assets()
{
    using namespace BoomAssets;
    russo      = Typeface::createSystemTypefaceFor (RussoOneRegular_ttf, (size_t) RussoOneRegular_ttfSize);
    barlowSemi = Typeface::createSystemTypefaceFor (BarlowCondensedSemiBold_ttf, (size_t) BarlowCondensedSemiBold_ttfSize);
    barlowBold = Typeface::createSystemTypefaceFor (BarlowCondensedBold_ttf, (size_t) BarlowCondensedBold_ttfSize);
    mono       = Typeface::createSystemTypefaceFor (ShareTechMonoRegular_ttf, (size_t) ShareTechMonoRegular_ttfSize);

    alu     = ImageCache::getFromMemory (alu_png, alu_pngSize);
    chassis = ImageCache::getFromMemory (chassis_png, chassis_pngSize);
    grain   = ImageCache::getFromMemory (grain_png, grain_pngSize);
    cap     = ImageCache::getFromMemory (cap_png, cap_pngSize);
    glass   = ImageCache::getFromMemory (glass_png, glass_pngSize);
    screw   = ImageCache::getFromMemory (screw_png, screw_pngSize);
}

const Assets& assets()
{
    // Der Editor hält einen SharedResourcePointer<Assets> - solange er offen ist, ist das hier dasselbe Objekt.
    return *SharedResourcePointer<Assets>();
}

Font barlow (float px, bool bold, float spacing) { return makeFont (bold ? assets().barlowBold : assets().barlowSemi, px, spacing); }
Font russo (float px, float spacing)             { return makeFont (assets().russo, px, spacing); }
Font mono (float px, float spacing)              { return makeFont (assets().mono, px, spacing); }

void text (Graphics& g, const String& s, const Font& f, Colour c, Rectangle<float> line, Justification j, Colour shadow, float dy)
{
    g.setFont (f);
    if (! shadow.isTransparent())
    {
        g.setColour (shadow);
        g.drawText (s, line.translated (0.0f, dy), j, false);
    }
    g.setColour (c);
    g.drawText (s, line, j, false);
}

void outerShadow (Graphics& g, const Path& p, Colour c, float blur, Point<float> offset)
{
    if (blur < 0.5f)
    {
        hardShadow (g, p, c, offset);
        return;
    }
    DropShadow (c, jmax (1, roundToInt (blur)), offset.roundToInt()).drawForPath (g, p);
}

void innerShadow (Graphics& g, const Path& p, Colour c, float blur, Point<float> offset)
{
    g.saveState();
    g.reduceClipRegion (p);
    Path inverse;
    inverse.addRectangle (p.getBounds().expanded (blur * 2.0f + std::abs (offset.x) + std::abs (offset.y) + 4.0f));
    inverse.addPath (p);
    inverse.setUsingNonZeroWinding (false);
    outerShadow (g, inverse, c, blur, offset);
    g.restoreState();
}

void led (Graphics& g, Point<float> c, float d, Colour colour, bool on, float opacity)
{
    const float r = d * 0.5f;
    if (opacity < 0.999f)
        g.beginTransparencyLayer (opacity);

    if (on)
    {
        // Glühen: 0,7 × Ø voll und 1,8 × Ø mit 60 %
        for (auto [extent, alpha] : { std::pair { 1.8f * d, 0.6f * 0.5f }, std::pair { 0.7f * d, 0.6f } })
        {
            const float outer = r + extent;
            ColourGradient glow (colour.withAlpha (alpha), c.x, c.y, colour.withAlpha (0.0f), c.x + outer, c.y, true);
            glow.addColour (r / outer, colour.withAlpha (alpha));
            glow.addColour ((r + extent * 0.35f) / outer, colour.withAlpha (alpha * 0.4f));
            g.setGradientFill (glow);
            g.fillEllipse (c.x - outer, c.y - outer, outer * 2.0f, outer * 2.0f);
        }
    }
    else
    {
        g.setColour (Colours::white.withAlpha (0.07f));
        g.fillEllipse (c.x - r, c.y - r + 1.0f, d, d);
    }

    g.setColour (Colours::black.withAlpha (0.75f));
    g.fillEllipse (c.x - r - 1.0f, c.y - r - 1.0f, d + 2.0f, d + 2.0f);

    const Point<float> hot (c.x - r + 0.35f * d, c.y - r + 0.30f * d);
    const float reach = 0.955f * d;
    ColourGradient body (on ? Colours::white : Colour (0xff4d4f54), hot.x, hot.y,
                         on ? Colours::black.withAlpha (0.35f).overlaidWith (colour.withAlpha (0.65f)) : Colour (0xff0e0f10),
                         hot.x + reach, hot.y, true);
    if (on)
    {
        body.addColour (0.42, colour);
        body.addColour (0.70, colour);
    }
    else
        body.addColour (0.55, Colour (0xff232427));
    g.setGradientFill (body);
    g.fillEllipse (c.x - r, c.y - r, d, d);

    if (opacity < 0.999f)
        g.endTransparencyLayer();
}

void Layer::draw (Graphics& g, Rectangle<int> area, const std::function<void (Graphics&)>& render)
{
    const float s = jmax (0.25f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (image.isNull() || ! approximatelyEqual (s, scale))
    {
        image = Image (Image::ARGB, jmax (1, (int) std::ceil ((float) area.getWidth() * s)),
                       jmax (1, (int) std::ceil ((float) area.getHeight() * s)), true);
        Graphics cg (image);
        cg.addTransform (AffineTransform::scale (s));
        render (cg);
        scale = s;
    }
    g.drawImageTransformed (image, AffineTransform::scale (1.0f / scale).translated ((float) area.getX(), (float) area.getY()));
}

//==============================================================================
Knob::Knob (AudioProcessorValueTreeState& state, const String& paramId, int diameter, Colour accentColour,
            const String& labelText, const String& name, Unit u, bool isBipolar, bool hasRing)
    : displayName (name), size (diameter), accent (accentColour), label (labelText), unit (u), bipolar (isBipolar), ring (hasRing)
{
    setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    setMouseDragSensitivity (180);
    setWantsKeyboardFocus (true);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    setName (paramId);

    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *this);
    if (auto* p = state.getParameter (paramId))
        setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));

    // Beschriftung darf breiter sein als der Regler (CSS nowrap): Komponente verbreitern, Regler bleibt mittig
    const int w = roundToInt ((float) size * 1.55f);
    const int labelW = label.isEmpty() ? 0 : (int) std::ceil (textWidth (barlow (11.0f, true, 1.5f), label)) + 4;
    xOffset = jmax (0, (labelW - w + 1) / 2);
    setSize (w + 2 * xOffset, w + (label.isEmpty() ? 0 : 18));
}

Point<float> Knob::centre() const
{
    const float w = (float) roundToInt ((float) size * 1.55f);
    return { (float) xOffset + w * 0.5f, w * 0.5f };
}

bool Knob::hitTest (int x, int y)
{
    const auto c = centre();
    return Point<float> ((float) x, (float) y).getDistanceFrom (c) <= c.y || (float) y > c.y * 2.0f;
}

void Knob::resized() { base.invalidate(); overlay.invalidate(); }

void Knob::setDim (bool shouldDim)
{
    if (dim != shouldDim)
    {
        dim = shouldDim;
        repaint();
    }
}

String Knob::valueText() const
{
    const double v = getValue();
    switch (unit)
    {
        case Unit::percent01: return String (roundToInt (v * 100.0)) + " %";
        case Unit::percent:   return String (roundToInt (v)) + " %";
        case Unit::hz:        return v >= 1000.0 ? String (v / 1000.0, v >= 10000.0 ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz";
        case Unit::db:        return (v > 0.05 ? "+" : "") + String (v, 1) + " dB";
    }
    return {};
}

void Knob::paint (Graphics& g)
{
    const float S = (float) size;
    const auto c = centre();
    const int W = roundToInt (c.y * 2.0f);
    const float v = (float) jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
    const float ang = -135.0f + v * 270.0f;

    // 1) Kontaktschatten und Schatten des Rändelrands
    base.draw (g, { 0, 0, getWidth(), W }, [S, c] (Graphics& cg)
    {
        const Point<float> ao (c.x, c.y + 0.06f * S);
        const float aoR = 0.62f * S;
        ColourGradient grad (Colours::black.withAlpha (0.6f), ao.x, ao.y, Colours::transparentBlack, ao.x + aoR * 0.7f, ao.y, true);
        grad.addColour (0.4 / 0.7, Colours::black.withAlpha (0.45f));
        cg.setGradientFill (grad);
        cg.fillEllipse (ao.x - aoR, ao.y - aoR, aoR * 2.0f, aoR * 2.0f);

        const auto skirt = circle (c, S * 0.5f);
        outerShadow (cg, skirt, Colours::black.withAlpha (0.7f), 0.18f * S, { 0.0f, (float) roundToInt (0.11f * S) });
        outerShadow (cg, skirt, Colours::black.withAlpha (0.85f), 3.0f, { 0.0f, 2.0f });
    });

    // 2) Skala
    const int n = size >= 80 ? 31 : (size >= 40 ? 21 : 13);
    const float tl = (float) jmax (3, roundToInt (S * 0.09f));
    const float gap = (float) jmax (3, roundToInt (S * 0.07f));
    const float tr = S * 0.5f + gap + tl * 0.5f;
    const float tw = size >= 40 ? 2.0f : 1.5f;
    Path lit, unlit;
    for (int i = 0; i < n; ++i)
    {
        const float f = (float) i / (float) (n - 1);
        const bool major = i % 5 == 0 || i == n - 1;
        const float len = major ? tl + 1.0f : tl;
        bool isLit = bipolar ? ((f >= 0.5f && f <= v + 1e-6f) || (f <= 0.5f && f >= v - 1e-6f))
                             : (v > 0.004f && f <= v + 1e-6f);
        if (bipolar && std::abs (f - 0.5f) < 1e-6f)
            isLit = true;
        Path t;
        t.addRoundedRectangle (-tw * 0.5f, -tr - len * 0.5f, tw, len, 1.0f);
        (isLit ? lit : unlit).addPath (t, AffineTransform::rotation (degToRad (-135.0f + f * 270.0f)).translated (c));
    }
    g.setColour (col::tickOff);
    g.fillPath (unlit);
    if (! lit.isEmpty())
    {
        if (! dim)
            outerShadow (g, lit, ring ? accent : accent.withAlpha (0.73f), ring ? 6.0f : 4.0f, {});
        g.setColour (dim ? col::tickDim : accent);
        g.fillPath (lit);
    }

    // 3) LED-Bogen (Magnitude)
    if (ring)
    {
        const float R = (float) roundToInt (tr + tl * 0.5f + 5.0f);
        const float mid = R - 2.25f;
        const PathStrokeType stroke (3.5f, PathStrokeType::curved, PathStrokeType::butt);
        Path all, done;
        all.addCentredArc (c.x, c.y, mid, mid, 0.0f, degToRad (-135.0f), degToRad (135.0f), true);
        g.setColour (Colours::white.withAlpha (0.07f));
        g.strokePath (all, stroke);
        if (v > 0.001f)
        {
            done.addCentredArc (c.x, c.y, mid, mid, 0.0f, degToRad (-135.0f), degToRad (ang), true);
            Path solid;
            stroke.createStrokedPath (solid, done);
            if (! dim)
                outerShadow (g, solid, accent.withAlpha (0.85f), 10.0f, {});
            g.setColour (dim ? col::tickDim : accent);
            g.fillPath (solid);
        }
    }

    // 4) Rändelrand: Segmente alle 4°, drehen mit
    const float sr = S * 0.5f;
    const Rectangle<float> skirtBox (c.x - sr, c.y - sr, S, S);
    g.setColour (Colour (0xff18191c));
    g.fillEllipse (skirtBox);
    Path ridges;
    for (int k = 0; k < 45; ++k)
    {
        const float a0 = degToRad (ang + (float) k * 8.0f);
        ridges.addPieSegment (skirtBox, a0, a0 + degToRad (4.0f), 0.0f);
    }
    g.setColour (Colour (0xff3a3c41));
    g.fillPath (ridges);

    // 5) Glanz, Korn, Kappe (fest)
    overlay.draw (g, { 0, 0, getWidth(), W }, [S, c, skirtBox] (Graphics& cg)
    {
        const auto skirt = roundRect (skirtBox, S * 0.5f);
        const Point<float> hl (c.x, skirtBox.getY() + 0.28f * S);
        const float reach = 0.8766f * S;
        ColourGradient shine (Colours::white.withAlpha (0.2f), hl.x, hl.y, Colours::black.withAlpha (0.4f), hl.x + reach * 0.85f, hl.y, true);
        shine.addColour (0.45 / 0.85, Colours::transparentWhite);
        cg.setGradientFill (shine);
        cg.fillPath (skirt);
        tiled (cg, skirt, assets().grain, 48.0f, 0.8f, skirtBox.getTopLeft());
        innerShadow (cg, skirt, Colours::white.withAlpha (0.22f), 1.0f, { 0.0f, 1.0f });
        innerShadow (cg, skirt, Colours::black.withAlpha (0.6f), 2.0f, { 0.0f, -1.0f });

        const float capR = 0.37f * S;
        const Rectangle<float> capBox (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
        const auto cap = circle (c, capR);
        outerShadow (cg, cap, Colours::black.withAlpha (0.75f), 2.0f, { 0.0f, 1.0f });
        cg.setColour (Colours::black.withAlpha (0.4f));
        cg.fillEllipse (capBox.expanded (1.0f));
        stretched (cg, cap, assets().cap, capBox, 1.0f);
        innerShadow (cg, cap, Colours::black.withAlpha (0.25f), 3.0f, { 0.0f, -2.0f });
        innerShadow (cg, cap, Colours::white.withAlpha (0.7f), 2.0f, { 0.0f, 2.0f });
        const float d = capR * 2.0f;
        ColourGradient tint (Colours::black.withAlpha (0.28f), c.x, capBox.getY() + 1.2f * d,
                             Colours::transparentBlack, c.x + 1.3f * d * 0.6f, capBox.getY() + 1.2f * d, true);
        cg.setGradientFill (tint);
        cg.fillPath (cap);
    });

    // 6) Zeiger (dreht mit)
    const float pw = (float) jmax (2, roundToInt (S * 0.05f));
    Path pointer;
    pointer.addRoundedRectangle (-pw * 0.5f, -sr + (float) roundToInt (S * 0.05f), pw, (float) roundToInt (S * 0.36f), 2.0f);
    pointer.applyTransform (AffineTransform::rotation (degToRad (ang)).translated (c));
    if (! dim)
        outerShadow (g, pointer, accent, 4.0f, {});
    g.setColour (dim ? col::pointerDim : accent);
    g.fillPath (pointer);

    if (label.isNotEmpty())
        text (g, label, barlow (11.0f, true, 1.5f), dim ? col::textMuted : Colour (0xffe6e4dd),
              { 0.0f, (float) W, (float) getWidth(), 16.0f }, Justification::centred, Colours::black.withAlpha (0.8f));

    if (hasKeyboardFocus (false))
    {
        g.setColour (col::display.withAlpha (0.6f));
        g.drawEllipse (skirtBox.expanded (3.0f), 1.0f);
    }
}

void Knob::mouseDown (const MouseEvent& e)
{
    userEdit = true;
    lastMouse = virtualMouse = e.position;
    Slider::mouseDown (e);
}

void Knob::mouseDrag (const MouseEvent& e)
{
    // Shift = fein: der Weg der Maus zählt nur zu einem Viertel
    const auto delta = e.position - lastMouse;
    lastMouse = e.position;
    virtualMouse += delta * (e.mods.isShiftDown() ? 0.25f : 1.0f);
    userEdit = true;
    Slider::mouseDrag (e.withNewPosition (virtualMouse));
}

void Knob::mouseUp (const MouseEvent& e)
{
    Slider::mouseUp (e.withNewPosition (virtualMouse));
    userEdit = false;
}

void Knob::mouseDoubleClick (const MouseEvent& e)
{
    userEdit = true;
    Slider::mouseDoubleClick (e);
    userEdit = false;
}

void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    userEdit = true;
    Slider::mouseWheelMove (e, w);
    userEdit = false;
}

bool Knob::keyPressed (const KeyPress& key)
{
    const double step = key.getModifiers().isShiftDown() ? 0.005 : 0.02;
    double dir = 0.0;
    if (key.isKeyCode (KeyPress::upKey) || key.isKeyCode (KeyPress::rightKey)) dir = 1.0;
    if (key.isKeyCode (KeyPress::downKey) || key.isKeyCode (KeyPress::leftKey)) dir = -1.0;
    if (dir == 0.0)
        return false;

    userEdit = true;
    setValue (proportionOfLengthToValue (jlimit (0.0, 1.0, valueToProportionOfLength (getValue()) + dir * step)));
    userEdit = false;
    return true;
}

void Knob::valueChanged()
{
    repaint();
    if (userEdit && onUserChange)
        onUserChange (*this);
}

//==============================================================================
namespace
{
    struct PadColours { Colour g0, g1, g2, g3, glow; };
    PadColours padColours (ModulePad::Group group)
    {
        switch (group)
        {
            case ModulePad::Group::orange: return { Colour (0xffffb071), Colour (0xffff7a1a), Colour (0xffd6560a), Colour (0xff7e3405), col::orange };
            case ModulePad::Group::amber:  return { Colour (0xffffe27e), Colour (0xfff2c230), Colour (0xffc8980f), Colour (0xff7a5d06), col::amber };
            case ModulePad::Group::ivory:  break;
        }
        return { Colour (0xffffffff), Colour (0xffebe7da), Colour (0xffc6c2b4), Colour (0xff76736a), col::ivory };
    }
}

ModulePad::ModulePad (AudioProcessorValueTreeState& state, const String& paramId, Group g, const String& labelText)
    : Button (labelText), group (g)
{
    setClickingTogglesState (true);
    setTitle (pb::tr ("label.padTitle", labelText));
    attachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);
}

void ModulePad::setBypassed (bool b)
{
    if (bypassed != b)
    {
        bypassed = b;
        repaint();
    }
}

Rectangle<float> ModulePad::padArea (bool on) const
{
    return { std::round (((float) getWidth() - 70.0f) * 0.5f), 23.0f + (on ? 3.0f : 0.0f), 70.0f, 32.0f };
}

bool ModulePad::hitTest (int x, int y)
{
    return padArea (false).expanded (6.0f, 8.0f).contains ((float) x, (float) y);
}

void ModulePad::paintButton (Graphics& g, bool, bool)
{
    const bool on = getToggleState();
    const bool lit = on && ! bypassed;
    const auto pc = padColours (group);
    const auto r = padArea (on);
    const auto pad = roundRect (r, 5.0f);

    led (g, { (float) getWidth() * 0.5f, 12.5f }, 9.0f, col::ledRed, lit);

    if (on)
    {
        if (lit)
            outerShadow (g, pad, pc.glow.withAlpha (0x55 / 255.0f), 16.0f, {});
        outerShadow (g, pad, Colours::black.withAlpha (0.7f), 4.0f, { 0.0f, 2.0f });
        hardShadow (g, pad, pc.g3, { 0.0f, 1.0f });
    }
    else
    {
        outerShadow (g, pad, Colours::black.withAlpha (0.75f), 9.0f, { 0.0f, 6.0f });
        hardShadow (g, pad, pc.g3, { 0.0f, 4.0f });
    }

    g.setGradientFill (vertical (r, { { 0.0, pc.g0 }, { 0.45, pc.g1 }, { 1.0, pc.g2 } }));
    g.fillPath (pad);
    if (lit)
    {
        const Point<float> hc (r.getCentreX(), r.getY() + r.getHeight() * 0.45f);
        const float rx = 0.7f * r.getWidth() * 0.7f, ry = 0.6f * r.getHeight() * 0.7f;
        FillType ft (ColourGradient (Colours::white.withAlpha (0.32f), hc.x, hc.y, Colours::transparentWhite, hc.x + rx, hc.y, true));
        ft.transform = AffineTransform::scale (1.0f, ry / rx, hc.x, hc.y);
        g.setFillType (ft);
        g.fillPath (pad);
    }
    else if (! on)
    {
        g.setColour (Colours::black.withAlpha (0.2f));
        g.fillPath (pad);
    }

    tiled (g, roundRect (r.reduced (1.0f), 4.0f), assets().grain, 64.0f, 0.9f, r.getTopLeft());

    // eingelassene Griffmulde
    const Rectangle<float> dish (r.getX() + 12.0f, r.getY() + 8.0f, r.getWidth() - 24.0f, r.getHeight() - 17.0f);
    const auto dishPath = roundRect (dish, 2.0f);
    hardShadow (g, dishPath, Colours::white.withAlpha (0.35f), { 0.0f, 1.0f });
    g.setGradientFill (vertical (r, { { 0.0, pc.g0 }, { 0.45, pc.g1 }, { 1.0, pc.g2 } }));
    g.fillPath (dishPath);
    g.setColour (Colours::black.withAlpha (on ? 0.07f : 0.07f + 0.2f * 0.93f));
    g.fillPath (dishPath);
    innerShadow (g, dishPath, Colours::black.withAlpha (0.25f), 1.0f, { 0.0f, 1.0f });

    // Glanzkante oben
    {
        const Rectangle<float> gloss (r.getX() + 2.0f, r.getY() + 1.0f, r.getWidth() - 4.0f, 9.0f);
        Path gp;
        gp.addRoundedRectangle (gloss.getX(), gloss.getY(), gloss.getWidth(), gloss.getHeight(), 4.0f, 4.0f, true, true, false, false);
        g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.28f), 0.0f, gloss.getY(), Colours::transparentWhite, 0.0f, gloss.getBottom(), false));
        g.fillPath (gp);
    }

    innerShadow (g, pad, Colours::white.withAlpha (on ? 0.7f : 0.55f), 0.0f, { 0.0f, 1.0f });
    if (! on)
        innerShadow (g, pad, Colours::black.withAlpha (0.2f), 3.0f, { 0.0f, -2.0f });
    g.setColour (Colours::black.withAlpha (0.65f));
    g.drawRoundedRectangle (r.reduced (0.5f), 4.5f, 1.0f);

    if (hasKeyboardFocus (false))
    {
        g.setColour (col::display.withAlpha (0.7f));
        g.drawRoundedRectangle (r.expanded (2.5f), 6.0f, 1.5f);
    }

    const float labelY = 23.0f + 32.0f + (on ? 6.0f : 9.0f);
    boomui::text (g, getButtonText(), barlow (11.0f, true, 1.0f), lit ? col::text : Colour (0xff9a9c9f),
          { 0.0f, labelY, (float) getWidth(), 13.0f }, Justification::centred);
}

//==============================================================================
ModeSelector::ModeSelector (AudioProcessorValueTreeState& state, const String& paramId, std::vector<Entry> list, Colour c, int rowGap)
    : entries (std::move (list)), accent (c), gap (rowGap),
      attachment (*state.getParameter (paramId), [this] (float v) { value = roundToInt (v); repaint(); }, state.undoManager)
{
    setSize (72, preferredHeight());
    setMouseCursor (MouseCursor::PointingHandCursor);
    attachment.sendInitialUpdate();
}

void ModeSelector::setState (bool moduleActive, bool isBypassed)
{
    if (active != moduleActive || bypassed != isBypassed)
    {
        active = moduleActive;
        bypassed = isBypassed;
        repaint();
    }
}

void ModeSelector::paint (Graphics& g)
{
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const float y = (float) ((int) i * (16 + gap));
        const bool sel = entries[i].value == value;
        led (g, { 3.5f, y + 8.0f }, 7.0f, accent, sel && ! bypassed, active ? 1.0f : 0.5f);
        const auto c = sel ? (active ? Colour (0xfff4f2ec) : Colour (0xffb9b7b0)) : col::textMuted;
        text (g, pb::tr (entries[i].label).toUpperCase(), barlow (11.0f, sel, 1.0f), c, { 13.0f, y, (float) getWidth() - 13.0f, 16.0f });
    }
}

void ModeSelector::mouseDown (const MouseEvent& e)
{
    const int row = jlimit (0, (int) entries.size() - 1, e.y / (16 + gap));
    attachment.setValueAsCompleteGesture ((float) entries[(size_t) row].value);
}

//==============================================================================
void ModuleTitle::setOn (bool b)
{
    if (on != b)
    {
        on = b;
        repaint();
    }
}

void ModuleTitle::paint (Graphics& g)
{
    // Komponente beginnt 8 px links/oberhalb des Moduls (Platz für das Glühen)
    const auto stripe = roundRect ({ 8.0f, 8.0f, 22.0f, 3.0f }, 1.0f);
    if (on)
        outerShadow (g, stripe, colour.withAlpha (0x99 / 255.0f), 6.0f, {});
    g.setColour (on ? colour : Colour (0xff3d3f43));
    g.fillPath (stripe);
    text (g, title, barlow (16.0f, true, 2.5f), on ? col::text : col::textMuted, { 8.0f, 15.0f, 150.0f, 18.0f },
          Justification::centredLeft, Colours::black.withAlpha (0.8f));
}

//==============================================================================
void MiniLcd::setText (const String& s)
{
    if (s != content)
    {
        content = s;
        repaint();
    }
}

void MiniLcd::paint (Graphics& g)
{
    const auto f = mono (12.0f);
    const float w = jmax (52.0f, textWidth (f, content) + 12.0f);
    const Rectangle<float> box (0.0f, 0.0f, w, 20.0f);
    const auto p = roundRect (box, 3.0f);
    hardShadow (g, p, Colours::white.withAlpha (0.08f), { 0.0f, 1.0f });
    g.setGradientFill (vertical (box, { { 0.0, Colour (0xff1a0e05) }, { 1.0, Colour (0xff0b0603) } }));
    g.fillPath (p);
    innerShadow (g, p, Colours::black.withAlpha (0.95f), 3.0f, { 0.0f, 1.0f });
    const float x = (w - textWidth (f, content)) * 0.5f;
    glowText (g, content, f, { x, baselineFor (f, box) }, col::display, { { Colour (0xb3ff9628), 5.0f } });
}

//==============================================================================
namespace
{
    // Schwellen der 20 Segmente (dBFS), unten beginnend: 14 grün, 4 amber, 2 rot
    constexpr float segDb[20] { -45, -40, -36, -32, -28, -24, -21, -18, -15, -12, -10, -8, -6, -5,
                                -4, -3, -2, -1, -0.5f, 0.0f };
    Colour segColour (int i) { return i >= 18 ? Colour (0xffff3b2a) : (i >= 14 ? Colour (0xffffc22e) : Colour (0xff3fd85e)); }
    Rectangle<float> segRect (int i) { return { 6.0f, 30.0f + (float) (19 - i) * 11.0f, 22.0f, 8.0f }; }
}

void LedMeter::push (float peak, float dtMs)
{
    level = jmax (peak, level * std::pow (0.84f, dtMs / 60.0f));
    if (peak >= 0.9999f)
        clipMs = 600.0f;
    else
        clipMs = jmax (0.0f, clipMs - dtMs);

    const int segs = litSegments();
    const bool clip = clipMs > 0.0f;
    if (segs != shownSegs || clip != shownClip)
    {
        shownSegs = segs;
        shownClip = clip;
        repaint();
    }
}

int LedMeter::litSegments() const
{
    const float db = Decibels::gainToDecibels (level, -100.0f);
    int n = 0;
    while (n < 20 && db >= segDb[n] - 0.01f)
        ++n;
    return n;
}

void LedMeter::paint (Graphics& g)
{
    const Rectangle<int> panelArea (0, 0, 34, 276);
    back.draw (g, { 0, 0, 34, 277 }, [] (Graphics& cg)
    {
        const Rectangle<float> r (0.0f, 0.0f, 34.0f, 276.0f);
        const auto p = roundRect (r, 6.0f);
        hardShadow (cg, p, Colours::white.withAlpha (0.07f), { 0.0f, 1.0f });
        cg.setGradientFill (vertical (r, { { 0.0, Colour (0xff0b0b0c) }, { 1.0, Colour (0xff121315) } }));
        cg.fillPath (p);
        innerShadow (cg, p, Colours::black.withAlpha (0.95f), 5.0f, { 0.0f, 2.0f });
        for (int i = 0; i < 20; ++i)
        {
            const auto s = roundRect (segRect (i), 1.5f);
            cg.setColour (segColour (i).withAlpha (0x1c / 255.0f));
            cg.fillPath (s);
            innerShadow (cg, s, Colours::black.withAlpha (0.7f), 1.0f, { 0.0f, 1.0f });
        }
    });

    const int n = shownSegs < 0 ? 0 : shownSegs;
    for (int i = 0; i < n; ++i)
        softGlow (g, segRect (i), segColour (i), 0x77 / 255.0f);
    for (int i = 0; i < n; ++i)
    {
        const auto r = segRect (i);
        const auto c = segColour (i);
        g.setGradientFill (ColourGradient (c.interpolatedWith (Colours::white, 0.33f), 0.0f, r.getY(), c, 0.0f, r.getY() + r.getHeight() * 0.45f, false));
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (Colours::black.withAlpha (0.25f));
        g.fillRect (r.getX() + 1.0f, r.getBottom() - 1.0f, r.getWidth() - 2.0f, 1.0f);
    }

    led (g, { 17.0f, 13.0f }, 14.0f, col::clipRed, shownClip);

    glassLayer.draw (g, panelArea, [] (Graphics& cg)
    {
        const Rectangle<float> r (0.0f, 0.0f, 34.0f, 276.0f);
        stretched (cg, roundRect (r, 6.0f), assets().glass, r, 0.6f);
    });
}

//==============================================================================
namespace
{
    Rectangle<float> cellRect (int col, int row) { return { 16.0f + (float) col * 14.0f, 11.0f + (float) row * 11.0f, 10.0f, 8.0f }; }
    Colour rowColour (int row) { const int h = 8 - row; return h >= 8 ? Colour (0xffff3b2a) : (h >= 6 ? Colour (0xffffb02e) : col::orange); }
}

void HitMatrix::push (int newStep, float peak, bool hit, bool isBypassed)
{
    bool changed = isBypassed != bypassed;
    bypassed = isBypassed;
    stepPeak = jmax (stepPeak, peak);

    if (newStep != step)
    {
        // Spalte des vergangenen 16tels übernehmen (neueste rechts)
        const float db = Decibels::gainToDecibels (stepPeak, -100.0f);
        for (int i = 0; i < 15; ++i)
            history[i] = history[i + 1];
        history[15] = jlimit (0.0f, 1.05f, (db + 42.0f) / 42.0f);
        stepPeak = 0.0f;
        step = newStep;
        if (isPositiveAndBelow (step, 16))
            hits[step] = false;
        changed = true;
    }

    if (hit && ! bypassed && isPositiveAndBelow (step, 16) && ! hits[step])
    {
        hits[step] = true;
        changed = true;
    }

    if (changed)
        repaint();
}

void HitMatrix::paint (Graphics& g)
{
    back.draw (g, { 0, 0, 252, 109 }, [] (Graphics& cg)
    {
        const Rectangle<float> r (0.0f, 0.0f, 252.0f, 108.0f);
        const auto p = roundRect (r, 6.0f);
        hardShadow (cg, p, Colours::white.withAlpha (0.07f), { 0.0f, 1.0f });
        cg.setColour (Colour (0xff0c0c0d));
        cg.fillPath (p);
        innerShadow (cg, p, Colours::black.withAlpha (0.95f), 7.0f, { 0.0f, 2.0f });
        cg.setColour (Colours::black.withAlpha (0.7f));
        cg.drawRoundedRectangle (r.reduced (0.5f), 5.5f, 1.0f);
        for (int row = 0; row < 8; ++row)
            for (int c = 0; c < 16; ++c)
            {
                const auto cell = roundRect (cellRect (c, row), 2.0f);
                cg.setColour (Colour (0xff2a1a10));
                cg.fillPath (cell);
                innerShadow (cg, cell, Colours::black.withAlpha (0.6f), 1.0f, { 0.0f, 1.0f });
            }
    });

    for (int pass = 0; pass < 2; ++pass)
        for (int row = 0; row < 8; ++row)
        {
            const int h = 8 - row;
            const auto c = rowColour (row);
            for (int col = 0; col < 16; ++col)
            {
                if (history[col] * 8.0f < (float) h - 0.4f)
                    continue;
                const auto r = cellRect (col, row);
                if (pass == 0)
                    softGlow (g, r, c, 0xaa / 255.0f);
                else
                {
                    g.setGradientFill (ColourGradient (c.interpolatedWith (Colours::white, 0.4f), 0.0f, r.getY(), c, 0.0f, r.getCentreY(), false));
                    g.fillRoundedRectangle (r, 2.0f);
                }
            }
        }

    glassLayer.draw (g, { 0, 0, 252, 108 }, [] (Graphics& cg)
    {
        const Rectangle<float> r (0.0f, 0.0f, 252.0f, 108.0f);
        const auto p = roundRect (r, 6.0f);
        // Glanz: 165°-Verlauf mit harter Kante bei 40 %
        const float ang = degToRad (165.0f - 90.0f);
        const Point<float> dir (std::cos (ang), std::sin (ang));
        const float half = std::abs (r.getWidth() * 0.5f * dir.x) + std::abs (r.getHeight() * 0.5f * dir.y);
        const auto from = r.getCentre() - dir * half, to = r.getCentre() + dir * half;
        ColourGradient gloss (Colours::white.withAlpha (0.08f), from, Colours::transparentWhite, to, false);
        gloss.addColour (0.40, Colours::white.withAlpha (0.02f));
        gloss.addColour (0.41, Colours::transparentWhite);
        cg.setGradientFill (gloss);
        cg.fillPath (p);
        stretched (cg, p, assets().glass, r, 0.75f);
    });

    // Lauflicht: aktuelles 16tel hell, erkannte Schläge orange
    for (int i = 0; i < 16; ++i)
    {
        const Point<float> c (16.0f + (float) i * 14.0f + 5.0f, 121.0f);
        if (i == step && ! bypassed)
            led (g, c, 7.0f, Colour (0xffffe3b0), true);
        else if (hits[i])
            led (g, c, 7.0f, col::orange, true, 0.85f);
        else
            led (g, c, 7.0f, col::orange, false);
    }
}

//==============================================================================
PresetDisplay::PresetDisplay (AudioProcessor& p) : processor (p)
{
    setSize (384, 68);
    setTitle ("Preset");
}

void PresetDisplay::setLines (int index, const String& newName, const String& newLine2)
{
    if (index != preset || newName != name || newLine2 != line2)
    {
        preset = index;
        name = newName;
        line2 = newLine2;
        repaint();
    }
}

// Komponente beginnt 1 px oberhalb des Rahmens (Lichtkante)
Rectangle<float> PresetDisplay::prevArea() const { return { 6.0f + 304.0f, 7.0f + 8.0f, 26.0f, 22.0f }; }
Rectangle<float> PresetDisplay::nextArea() const { return { 6.0f + 336.0f, 7.0f + 8.0f, 26.0f, 22.0f }; }

void PresetDisplay::paint (Graphics& g)
{
    const Rectangle<float> frame (0.0f, 1.0f, 384.0f, 66.0f), inner (6.0f, 7.0f, 372.0f, 54.0f);

    back.draw (g, getLocalBounds(), [frame, inner] (Graphics& cg)
    {
        const auto fp = roundRect (frame, 9.0f);
        hardShadow (cg, fp, Colours::black.withAlpha (0.35f), { 0.0f, -1.0f });
        hardShadow (cg, fp, Colours::white.withAlpha (0.9f), { 0.0f, 1.0f });
        cg.setGradientFill (vertical (frame, { { 0.0, Colour (0xff44464a) }, { 0.55, Colour (0xff1d1e21) }, { 1.0, Colour (0xff2b2c30) } }));
        cg.fillPath (fp);
        innerShadow (cg, fp, Colours::white.withAlpha (0.18f), 0.0f, { 0.0f, 1.0f });
        innerShadow (cg, fp, Colours::black.withAlpha (0.6f), 0.0f, { 0.0f, -1.0f });

        const auto ip = roundRect (inner, 4.0f);
        const Point<float> hc (inner.getX() + inner.getWidth() * 0.45f, inner.getY() + inner.getHeight() * 0.4f);
        const float rx = 0.8f * inner.getWidth(), ry = 1.2f * inner.getHeight();
        ColourGradient bg (Colour (0xff2b1606), hc.x, hc.y, Colour (0xff0a0502), hc.x + rx, hc.y, true);
        bg.addColour (0.65, Colour (0xff140b04));
        FillType ft (bg);
        ft.transform = AffineTransform::scale (1.0f, ry / rx, hc.x, hc.y);
        cg.setFillType (ft);
        cg.fillPath (ip);
        innerShadow (cg, ip, Colours::black.withAlpha (0.95f), 7.0f, { 0.0f, 2.0f });
        cg.setColour (Colours::black.withAlpha (0.8f));
        cg.drawRoundedRectangle (inner.reduced (0.5f), 3.5f, 1.0f);
    });

    // Text
    {
        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (inner.toNearestInt());
        const auto big = mono (24.0f);
        const Rectangle<float> line1 (inner.getX() + 14.0f, inner.getY() + 6.0f, 300.0f, 26.0f);
        const String num = String (preset + 1).paddedLeft ('0', 2);
        const float base1 = baselineFor (big, line1);
        const std::initializer_list<std::pair<Colour, float>> glow { { Colour (0x59ff6e14), 16.0f }, { Colour (0xbfff9628), 6.0f } };
        glowText (g, num, big, { line1.getX(), base1 }, col::display, glow);
        glowText (g, name.toUpperCase(), big, { line1.getX() + textWidth (big, num) + 14.0f, base1 }, col::display, glow);

        const auto small = mono (13.0f, 1.0f);
        const Rectangle<float> line2Box (line1.getX(), line1.getBottom(), 340.0f, 18.0f);
        glowText (g, line2, small, { line2Box.getX(), baselineFor (small, line2Box) }, col::display2,
                  { { Colour (0x99ff8c1e), 5.0f } });

        Path prev, next;
        const auto pa = prevArea(), na = nextArea();
        prev.addTriangle (pa.getCentreX() + 4.0f, pa.getCentreY() - 5.0f, pa.getCentreX() + 4.0f, pa.getCentreY() + 5.0f, pa.getCentreX() - 4.0f, pa.getCentreY());
        next.addTriangle (na.getCentreX() - 4.0f, na.getCentreY() - 5.0f, na.getCentreX() - 4.0f, na.getCentreY() + 5.0f, na.getCentreX() + 4.0f, na.getCentreY());
        Path arrows (prev);
        arrows.addPath (next);
        outerShadow (g, arrows, Colour (0xccff8c1e), 4.0f, {});
        g.setColour (col::display);
        g.fillPath (arrows);
    }

    front.draw (g, getLocalBounds(), [inner] (Graphics& cg)
    {
        const auto ip = roundRect (inner, 4.0f);
        Graphics::ScopedSaveState s (cg);
        cg.reduceClipRegion (ip);
        cg.setColour (Colours::black.withAlpha (0.22f));
        for (float y = inner.getY(); y < inner.getBottom(); y += 3.0f)
            cg.fillRect (inner.getX(), y, inner.getWidth(), 1.0f);

        const float ang = degToRad (162.0f - 90.0f);
        const Point<float> dir (std::cos (ang), std::sin (ang));
        const float half = std::abs (inner.getWidth() * 0.5f * dir.x) + std::abs (inner.getHeight() * 0.5f * dir.y);
        ColourGradient gloss (Colours::white.withAlpha (0.13f), inner.getCentre() - dir * half, Colours::transparentWhite, inner.getCentre() + dir * half, false);
        gloss.addColour (0.38, Colours::white.withAlpha (0.04f));
        gloss.addColour (0.39, Colours::transparentWhite);
        cg.setGradientFill (gloss);
        cg.fillPath (ip);
        stretched (cg, ip, assets().glass, inner, 1.0f);
    });
}

void PresetDisplay::mouseDown (const MouseEvent& e)
{
    const int n = processor.getNumPrograms(), cur = processor.getCurrentProgram();
    if (n <= 0)
        return;
    if (prevArea().contains (e.position)) { processor.setCurrentProgram ((cur + n - 1) % n); return; }
    if (nextArea().contains (e.position)) { processor.setCurrentProgram ((cur + 1) % n); return; }

    PopupMenu menu;
    for (int i = 0; i < n; ++i)
        menu.addItem (i + 1, processor.getProgramName (i), true, i == cur);
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this),
                        [safe = Component::SafePointer<PresetDisplay> (this)] (int result)
                        {
                            if (safe != nullptr && result > 0)
                                safe->processor.setCurrentProgram (result - 1);
                        });
}

//==============================================================================
BypassButton::BypassButton (AudioProcessorValueTreeState& state) : Button ("Bypass")
{
    setClickingTogglesState (true);
    setSize (92, 62);
    attachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (state, "bypass", *this);
}

bool BypassButton::hitTest (int, int y) { return y >= 13; }

void BypassButton::paintButton (Graphics& g, bool, bool)
{
    // Komponente: x 964, y 5 (LED oben, Mulde ab y 13)
    const bool on = getToggleState();
    led (g, { 46.0f, 4.0f }, 8.0f, col::clipRed, on);

    const Rectangle<float> well (0.0f, 13.0f, 92.0f, 48.0f);
    const auto wp = roundRect (well, 9.0f);
    hardShadow (g, wp, Colours::white.withAlpha (0.9f), { 0.0f, 1.0f });
    g.setGradientFill (vertical (well, { { 0.0, Colour (0xff8e9195) }, { 1.0, Colour (0xffd9dadc) } }));
    g.fillPath (wp);
    innerShadow (g, wp, Colours::black.withAlpha (0.55f), 3.0f, { 0.0f, 2.0f });

    const Rectangle<float> cap (4.0f, 17.0f + (on ? 3.0f : 0.0f), 84.0f, 38.0f);
    const auto cp = roundRect (cap, 6.0f);
    if (on)
    {
        outerShadow (g, cp, Colour (0xccff3c1e), 22.0f, {});
        outerShadow (g, cp, Colours::black.withAlpha (0.5f), 4.0f, { 0.0f, 2.0f });
        hardShadow (g, cp, Colour (0xff4a0c06), { 0.0f, 1.0f });
        const Point<float> hc (cap.getCentreX(), cap.getY() + cap.getHeight() * 0.38f);
        ColourGradient bg (Colour (0xffffc2ad), hc.x, hc.y, Colour (0xff9a160a), hc.x + 80.6f, hc.y, true);
        bg.addColour (0.34, Colour (0xffff4a2e));
        bg.addColour (0.74, Colour (0xffd4200f));
        FillType ft (bg);
        ft.transform = AffineTransform::scale (1.0f, 27.65f / 80.6f, hc.x, hc.y);
        g.setFillType (ft);
    }
    else
    {
        outerShadow (g, cp, Colours::black.withAlpha (0.45f), 10.0f, { 0.0f, 6.0f });
        hardShadow (g, cp, Colour (0xff4a0c06), { 0.0f, 4.0f });
        g.setGradientFill (vertical (cap, { { 0.0, Colour (0xffd24538) }, { 0.45, Colour (0xffad2418) }, { 1.0, Colour (0xff861810) } }));
    }
    g.fillPath (cp);
    tiled (g, roundRect (cap.reduced (1.0f), 5.0f), assets().grain, 64.0f, 0.9f, cap.getTopLeft());

    const Rectangle<float> dish (cap.getX() + 14.0f, cap.getY() + 9.0f, cap.getWidth() - 28.0f, cap.getHeight() - 20.0f);
    const auto dp = roundRect (dish, 3.0f);
    hardShadow (g, dp, Colours::white.withAlpha (0.25f), { 0.0f, 1.0f });
    g.setColour (Colours::black.withAlpha (0.1f));
    g.fillPath (dp);
    innerShadow (g, dp, Colours::black.withAlpha (0.3f), 1.0f, { 0.0f, 1.0f });

    innerShadow (g, cp, Colours::white.withAlpha (on ? 0.6f : 0.45f), 0.0f, { 0.0f, 1.0f });
    if (! on)
        innerShadow (g, cp, Colours::black.withAlpha (0.25f), 4.0f, { 0.0f, -2.0f });
    g.setColour (Colour (0xff3a0a06));
    g.drawRoundedRectangle (cap.reduced (0.5f), 5.5f, 1.0f);
}

//==============================================================================
BoomLookAndFeel::BoomLookAndFeel()
{
    setColour (TooltipWindow::backgroundColourId, Colour (0xff140b04));
    setColour (TooltipWindow::textColourId, col::display);
    setColour (TooltipWindow::outlineColourId, col::orange.withAlpha (0.5f));
    setColour (PopupMenu::backgroundColourId, Colour (0xff140b04));
    setColour (PopupMenu::textColourId, col::display);
    setColour (PopupMenu::highlightedBackgroundColourId, col::orange);
    setColour (PopupMenu::highlightedTextColourId, Colour (0xff1a1b1d));
}

Typeface::Ptr BoomLookAndFeel::getTypefaceForFont (const Font& f)
{
    if (f.getTypefaceName() == Font::getDefaultSansSerifFontName())
        return f.isBold() ? assets().barlowBold : assets().barlowSemi;
    return LookAndFeel_V4::getTypefaceForFont (f);
}
}
