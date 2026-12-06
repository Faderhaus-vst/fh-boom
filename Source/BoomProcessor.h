#pragma once

#include "PbPlugin.h"
#include "BoomDsp.h"

/** FH Boom: Drum- und 808-Enhancer. Kit-Prozessor mit eigener Oberfläche (80er-Drum-Machine). */
class BoomProcessor : public pb::Processor
{
public:
    BoomProcessor();

    static pb::Layout createLayout();

    juce::StringArray getEditorParameters() const override;
    juce::Point<int> getEditorSize() const override { return { 1080, 640 }; }
    juce::AudioProcessorEditor* createEditor() override;

    void prepareDsp (double sampleRate, int maxBlockSize, int numChannels) override;
    void resetDsp() override { dsp.reset(); }
    void processDsp (juce::AudioBuffer<float>&) override;

    //--- Presets (Programme) ------------------------------------------------------------------
    struct Preset { const char* name; std::vector<std::pair<const char*, float>> values; };
    static const std::vector<Preset>& presets();

    int getNumPrograms() override                       { return (int) presets().size(); }
    int getCurrentProgram() override                    { return currentPreset; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;

    BoomDsp& getDsp() noexcept { return dsp; }

    //--- nur für die Anzeige (verändert den Klang nicht) --------------------------------------
    /** Zähler der erkannten Anschläge am Eingang (steigt bei jedem Schlag um 1). */
    uint32_t getHitCount() const noexcept     { return hitCount.load(); }
    /** Tempo des Hosts (BPM, 120 wenn unbekannt). */
    double getHostBpm() const noexcept        { return hostBpm.load(); }
    /** Position des Hosts in Vierteln, negativ wenn der Host nicht läuft. */
    double getHostPpq() const noexcept        { return hostPpq.load(); }

private:
    void detectHits (const juce::AudioBuffer<float>&) noexcept;

    BoomDsp dsp;
    int currentPreset = 0;

    // Anschlagserkennung für das LED-Feld: schnelle gegen langsame Hüllkurve
    float hitFast = 0.0f, hitSlow = 0.0f, hitAttF = 0.0f, hitRelF = 0.0f, hitAttS = 0.0f, hitRelS = 0.0f;
    int hitHold = 0, hitHoldSamples = 0;
    std::atomic<uint32_t> hitCount { 0 };
    std::atomic<double> hostBpm { 120.0 }, hostPpq { -1.0 };
};
