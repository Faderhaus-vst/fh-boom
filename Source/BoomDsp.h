#pragma once

// FH Boom: Drum- und 808-Enhancer. Reiner DSP-Teil ohne JUCE-Processor, damit der Messtest ihn direkt prüfen kann.
//
// Kette (alles 0 Samples Latenz):
//   Input -> Punch -> Boost -> Sub-Generator -> Body -> Heat -> Sizzle -> Filter -> EQ -> Width
//         -> Mix (mit dem trockenen Eingang) -> Auto-Gain -> Output -> Polarität -> Clip
//
// Magnitude skaliert alle Module gemeinsam: 0 % = jedes Modul neutral (= unbearbeitetes Signal), 100 % = wie eingestellt.

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

class BoomDsp
{
public:
    enum BoostMode { kick1 = 0, kick2, eightOhEight, subMode };
    enum HeatMode { tube = 0, tape, fuzz, fold };
    enum SizzleMode { air = 0, grit, crisp };
    enum ClipMode { soft = 0, hard };
    enum Style { tight = 0, fat };

    struct Settings
    {
        float inputDb = 0.0f, outputDb = 0.0f;
        float mix = 1.0f;              // 0..1
        bool invert = false;
        int style = tight;
        float magnitude = 1.0f;        // 0..1
        bool autoGain = false;

        bool punchOn = true;   float punch = 0.0f;                         // 0..1
        bool boostOn = true;   float boost = 0.0f;  float boostHz = 55.0f;  int boostMode = kick1;
        bool subOn = true;     float sub = 0.0f;    bool subOctave = false;
        bool bodyOn = true;    float body = 0.0f;
        bool heatOn = true;    float heat = 0.0f;   int heatMode = tube;
        bool sizzleOn = true;  float sizzle = 0.0f; int sizzleMode = air;
        bool widthOn = false;  float width = 1.0f;  float widthHz = 120.0f; bool bassMono = true;   // width 0..2
        bool clipOn = false;   float clip = 0.0f;   int clipMode = soft;   float ceilingDb = -0.3f;
        bool filterOn = false; float hpHz = 20.0f;  float lpHz = 20000.0f; float tiltDb = 0.0f;
        bool eqOn = true;      float lowDb = 0.0f,  lowHz = 60.0f, midDb = 0.0f, midHz = 400.0f, highDb = 0.0f, highHz = 6000.0f;
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&);

    //--- für Anzeige und Test ------------------------------------------------------------------
    /** Größte Pegelabsenkung durch Clip seit dem letzten Abruf (dB, >= 0). */
    float getAndResetClipDb() noexcept        { return clipDb.exchange (0.0f); }
    /** Vom Sub-Generator erkannter Grundton (Hz, 0 = nichts erkannt). */
    float getDetectedHz() const noexcept      { return detectedHz.load(); }
    /** Aktuelle Auto-Gain-Korrektur (dB). */
    float getAutoGainDb() const noexcept      { return autoGainDb.load(); }
    /** Punch-Aktivität (0..1) für die Lauflicht-Anzeige. */
    float getAndResetPunchActivity() noexcept { return punchActivity.exchange (0.0f); }

    /** Frequenz der Body-Glocke je Stil. */
    static float bodyHzFor (int style) { return style == fat ? 150.0f : 210.0f; }
    /** Maximale Anhebung von Boost (dB) bei 100 %. */
    static constexpr float boostMaxDb = 12.0f;

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1[2] {}, z2[2] {};

        inline float process (float x, int ch) noexcept
        {
            const float y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return y;
        }
        void clear() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }
        void set (double b0_, double b1_, double b2_, double a0, double a1_, double a2_)
        {
            b0 = (float) (b0_ / a0); b1 = (float) (b1_ / a0); b2 = (float) (b2_ / a0);
            a1 = (float) (a1_ / a0); a2 = (float) (a2_ / a0);
        }
        void peak (double sr, double hz, double q, double db);
        void lowShelf (double sr, double hz, double q, double db);
        void highShelf (double sr, double hz, double q, double db);
        void lowPass (double sr, double hz, double q);
        void highPass (double sr, double hz, double q);
    };

    using Smooth = juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear>;

    void updateFilters (const Settings&);
    float processSub (float monoIn) noexcept;

    double sr = 48000.0;
    juce::AudioBuffer<float> dry;

    // geglättete Werte (pro Sample)
    Smooth inGain, outGain, mixS, punchS, subS, heatS, sizzleS, clipDriveS, clipOnS, widthS, widthValS, monoS,
           filterS, invertS, ceilingS;
    float heatComp = 1.0f, lastHeatDrive = -1.0f;
    int lastHeatMode = -1;
    // geglättet, aber nur alle paar Samples in Filterkoeffizienten umgesetzt
    Smooth boostDbS, boostHzS, bodyDbS, lowDbS, midDbS, highDbS, tiltDbS, airDbS, hpHzS, lpHzS, widthHzS;

    // Punch
    float envFast = 0, envSlow = 0;

    Biquad boostBell, boostShelf, bodyBell, airShelf, sizzleHp1, sizzleHp2, hp, lp, tiltLow, tiltHigh, eqLow, eqMid, eqHigh;
    Biquad widthHp1, widthHp2, heatDc;

    // Sub-Generator
    Biquad subLp1, subLp2;
    float subEnv = 0, subPhase = 0, subHz = 0, subLast = 0;
    int subSinceCrossing = 0;
    bool subFlip = false;

    // Auto-Gain
    float agIn = 0, agOut = 0, agGain = 1;

    int filterCounter = 0;
    bool firstBlock = true, currentOctave = false;
    std::atomic<float> clipDb { 0.0f }, detectedHz { 0.0f }, autoGainDb { 0.0f }, punchActivity { 0.0f };
};
