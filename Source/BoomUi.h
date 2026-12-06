#pragma once

// Bauteile der realistischen FH-Boom-Oberfläche: Gehäuse aus gesandstrahltem Metall, Kopf aus gebürstetem Alu,
// Rändelregler mit Alu-Kappe, beleuchtete Modul-Tasten, Bernstein-Display, LED-Meter und LED-Feld.
// Lichtquelle oben links. Alles selbst gezeichnet; Texturen und Schriften kommen aus BinaryData (BoomAssets).
// Statische Schichten werden einmal pro Pixel-Skalierung in Bilder gerendert und dann nur noch kopiert.

#include <juce_audio_processors/juce_audio_processors.h>

namespace boomui
{
    //==============================================================================
    namespace col
    {
        inline const juce::Colour orange { 0xffff7a1a }, amber { 0xfff2c230 }, ivory { 0xffebe7da };
        inline const juce::Colour ledRed { 0xffff3324 }, clipRed { 0xffff2b1c };
        inline const juce::Colour text { 0xfff1efe9 }, textMuted { 0xff8b8d91 }, textSoft { 0xffa3a19b };
        inline const juce::Colour display { 0xffffb23a }, display2 { 0xffe89a2e };
        inline const juce::Colour engrave { 0xff25262a };
        inline const juce::Colour tickOff { 0xff4a4d52 }, tickDim { 0xff6e7075 }, pointerDim { 0xff7d7f84 };
    }

    /** Texturen und Schriften, einmal pro Prozess geladen. */
    struct Assets
    {
        Assets();
        juce::Typeface::Ptr russo, barlowSemi, barlowBold, mono;
        juce::Image alu, chassis, grain, cap, glass, screw;
    };

    /** Barlow Condensed (600 oder 700), Größe wie CSS font-size, Sperrung in px. */
    juce::Font barlow (float px, bool bold = true, float spacing = 0.0f);
    juce::Font russo (float px, float spacing = 0.0f);
    juce::Font mono (float px, float spacing = 0.0f);
    const Assets& assets();

    /** Text in einer Zeile (CSS line box). shadow = Textschatten 0/dy. */
    void text (juce::Graphics&, const juce::String&, const juce::Font&, juce::Colour, juce::Rectangle<float> line,
               juce::Justification = juce::Justification::centredLeft,
               juce::Colour shadow = juce::Colours::transparentBlack, float shadowDy = 1.0f);

    /** CSS box-shadow außen (blur in px) bzw. innen (inset). */
    void outerShadow (juce::Graphics&, const juce::Path&, juce::Colour, float blur, juce::Point<float> offset);
    void innerShadow (juce::Graphics&, const juce::Path&, juce::Colour, float blur, juce::Point<float> offset);

    /** Runde LED mit Glühen (2 radiale Verläufe). */
    void led (juce::Graphics&, juce::Point<float> centre, float diameter, juce::Colour, bool on, float opacity = 1.0f);

    /** Bildschicht, die einmal pro Skalierung gerendert wird. */
    struct Layer
    {
        void draw (juce::Graphics&, juce::Rectangle<int> area, const std::function<void (juce::Graphics&)>& render);
        void invalidate() { image = {}; }
        juce::Image image;
        float scale = 0.0f;
    };

    //==============================================================================
    /** Drehregler: Kontaktschatten, Skala, Rändelrand (dreht mit), Alu-Kappe (fest), Zeiger, optional LED-Bogen. */
    class Knob : public juce::Slider
    {
    public:
        enum class Unit { percent01, percent, hz, db };

        Knob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, int diameter, juce::Colour accent,
              const juce::String& label, const juce::String& displayName, Unit, bool bipolar = false, bool ring = false);

        void setDim (bool);
        juce::String valueText() const;
        const juce::String displayName;
        std::function<void (Knob&)> onUserChange;
        int xOffset = 0;   // Knopf sitzt so weit rechts in der Komponente (breite Beschriftung)

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        bool keyPressed (const juce::KeyPress&) override;
        void valueChanged() override;

    private:
        bool hitTest (int x, int y) override;
        juce::Point<float> centre() const;

        const int size;
        const juce::Colour accent;
        const juce::String label;
        const Unit unit;
        const bool bipolar, ring;
        bool dim = false, userEdit = false;
        juce::Point<float> lastMouse, virtualMouse;
        Layer base, overlay;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    //==============================================================================
    /** Modul-Taste mit roter LED darüber und Beschriftung darunter (eine Spalte der Tastenleiste). */
    class ModulePad : public juce::Button
    {
    public:
        enum class Group { orange, amber, ivory };
        ModulePad (juce::AudioProcessorValueTreeState&, const juce::String& paramId, Group, const juce::String& label);
        void setBypassed (bool);
        void paintButton (juce::Graphics&, bool over, bool down) override;

    private:
        bool hitTest (int x, int y) override;
        juce::Rectangle<float> padArea (bool on) const;
        const Group group;
        bool bypassed = false;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    //==============================================================================
    /** Senkrechte Modus-Liste: LED (7 px) + Text. Für Auswahl-Parameter oder einen Schalter. */
    class ModeSelector : public juce::Component
    {
    public:
        struct Entry { juce::String label; int value; };
        ModeSelector (juce::AudioProcessorValueTreeState&, const juce::String& paramId, std::vector<Entry>, juce::Colour, int gap = 2);
        void setState (bool moduleActive, bool bypassed);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        int preferredHeight() const { return (int) entries.size() * (16 + gap) - gap; }

    private:
        std::vector<Entry> entries;
        juce::Colour accent;
        int gap, value = 0;
        bool active = true, bypassed = false;
        juce::ParameterAttachment attachment;
    };

    //==============================================================================
    /** Modul-Titel: Farbstreifen 22 × 3 und Titel. */
    class ModuleTitle : public juce::Component
    {
    public:
        ModuleTitle (const juce::String& title, juce::Colour c) : title (title), colour (c) { setInterceptsMouseClicks (false, false); }
        void setOn (bool);
        void paint (juce::Graphics&) override;

    private:
        juce::String title;
        juce::Colour colour;
        bool on = true;
    };

    /** Kleines Bernstein-LCD (Frequenzanzeige). */
    class MiniLcd : public juce::Component
    {
    public:
        MiniLcd() { setInterceptsMouseClicks (false, false); }
        void setText (const juce::String&);
        void paint (juce::Graphics&) override;

    private:
        juce::String content { "-- Hz" };
    };

    //==============================================================================
    /** Pegelmeter: 20 Segmente, Clip-Lampe, Glas. */
    class LedMeter : public juce::Component
    {
    public:
        LedMeter() { setInterceptsMouseClicks (false, false); }
        /** peak = linearer Spitzenwert seit dem letzten Aufruf, dtMs = Zeit seitdem. */
        void push (float peak, float dtMs);
        void paint (juce::Graphics&) override;

    private:
        int litSegments() const;
        float level = 0.0f;
        float clipMs = 0.0f;
        int shownSegs = -1;
        bool shownClip = false;
        Layer back, glassLayer;
    };

    //==============================================================================
    /** LED-Feld 16 × 8 (Ausgangspegel je 16tel) und Lauflicht mit erkannten Schlägen. */
    class HitMatrix : public juce::Component
    {
    public:
        HitMatrix() { setInterceptsMouseClicks (false, false); }
        /** step = aktuelles 16tel (0..15), peak = Ausgangsspitze seit dem letzten Aufruf, hit = Schlag erkannt. */
        void push (int step, float peak, bool hit, bool bypassed);
        void paint (juce::Graphics&) override;

    private:
        float history[16] {};
        bool hits[16] {};
        int step = -1;
        float stepPeak = 0.0f;
        bool stepHit = false, bypassed = false;
        Layer back, glassLayer;
    };

    //==============================================================================
    /** Preset-Display: Metallrahmen, Bernstein-Schrift, Scanlines, Glas. Pfeile wechseln das Programm. */
    class PresetDisplay : public juce::Component
    {
    public:
        PresetDisplay (juce::AudioProcessor&);
        void setLines (int presetIndex, const juce::String& name, const juce::String& line2);
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        juce::Rectangle<float> prevArea() const, nextArea() const;
        juce::AudioProcessor& processor;
        int preset = -1;
        juce::String name, line2;
        Layer back, front;
    };

    //==============================================================================
    /** Großer roter Bypass-Taster in einer Alu-Mulde mit Status-LED. */
    class BypassButton : public juce::Button
    {
    public:
        BypassButton (juce::AudioProcessorValueTreeState&);
        void paintButton (juce::Graphics&, bool over, bool down) override;

    private:
        bool hitTest (int x, int y) override;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    /** Abdunklung des Panels bei Bypass (42 % Schwarz). */
    class DimOverlay : public juce::Component
    {
    public:
        DimOverlay() { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0x6b060608)); }
    };

    /** LookAndFeel für Tooltips und Menüs im Stil des Displays. */
    class BoomLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        BoomLookAndFeel();
        juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    };
}
