#pragma once

// Realistische Oberfläche von FH Boom (1080 × 640): gebürsteter Alu-Kopf, gesandstrahltes Gehäuse,
// 8 Module, Magnitude in der Mitte, Tastenleiste, Filter / EQ / Master. Bauteile in BoomUi.*.
// Der Timer (30 Hz) liest nur Pegel, Hits und Zustände und lässt Meter, LED-Feld und Display neu zeichnen.

#include "BoomProcessor.h"
#include "BoomUi.h"
#include "PbI18n.h"

class BoomEditor : public juce::AudioProcessorEditor,
                   private juce::Timer,
                   private pb::i18n::Listener
{
public:
    explicit BoomEditor (BoomProcessor&);
    ~BoomEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override {}

private:
    void timerCallback() override;
    void languageChanged() override;
    void paintBackground (juce::Graphics&);

    boomui::Knob& knob (const juce::String& id, int size, juce::Colour, int x, int y, const juce::String& label,
                        const juce::String& displayName, boomui::Knob::Unit, bool bipolar = false, const juce::String& module = {});
    boomui::ModeSelector& modes (const juce::String& id, std::vector<boomui::ModeSelector::Entry>, juce::Colour, int x, int y,
                                 const juce::String& module, int gap = 2);

    juce::SharedResourcePointer<boomui::Assets> assetsHolder;   // Texturen und Schriften (vor allem anderen)
    BoomProcessor& processor;
    boomui::BoomLookAndFeel look;
    juce::TooltipWindow tooltips { this, 600 };
    boomui::Layer background;

    struct Module { juce::String id; juce::Colour colour; std::unique_ptr<boomui::ModuleTitle> title; };
    std::vector<Module> modules;
    juce::OwnedArray<boomui::Knob> knobs;
    std::vector<juce::String> knobModule;          // je Regler: Modul, das ihn abdunkelt ("" = nie)
    juce::OwnedArray<boomui::ModeSelector> modeSelectors;
    std::vector<juce::String> modeModule;
    juce::OwnedArray<boomui::ModulePad> pads;

    boomui::MiniLcd subLcd, bodyLcd;
    boomui::LedMeter inMeter, outMeter;
    boomui::HitMatrix matrix;
    boomui::PresetDisplay display { processor };
    boomui::BypassButton bypass { processor.params };
    boomui::DimOverlay dimOverlay;

    // Display-Zeile 2 beim Drehen (1,4 s)
    juce::String touchedText;
    double touchedUntil = 0.0;

    // Lauflicht ohne laufenden Host
    double freeRunMs = 0.0, lastTickMs = 0.0;
    uint32_t lastHitCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoomEditor)
};
