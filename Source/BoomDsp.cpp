#include "BoomDsp.h"

using namespace juce;

namespace
{
    constexpr int updateInterval = 16;   // Filterkoeffizienten alle 16 Samples aus den geglätteten Werten
    constexpr double pi = MathConstants<double>::pi;

    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }

    double clampHz (double hz, double sr) { return jlimit (10.0, sr * 0.45, hz); }

    float heatShape (int mode, float u) noexcept
    {
        switch (mode)
        {
            case BoomDsp::tube:  return std::tanh (u + 0.3f) - 0.29131261f;             // tanh(0.3): asymmetrisch, gerade Obertöne
            case BoomDsp::tape:  return 0.63661977f * std::atan (u);                     // weich, rund
            case BoomDsp::fuzz:  { const float v = jlimit (-1.0f, 1.0f, u); return 1.5f * v - 0.5f * v * v * v; }
            case BoomDsp::fold:  return std::sin (u * 1.5707963f);                       // faltet über 1 zurück
            default:             return u;
        }
    }

    /** Phasenverzug zweier Butterworth-Tiefpässe 2. Ordnung bei f (in Zyklen). */
    float lowpassLagCycles (float hz, float cutoff) noexcept
    {
        const float r = hz / cutoff;
        return 2.0f * std::atan2 (1.41421356f * r, 1.0f - r * r) / (2.0f * MathConstants<float>::pi);
    }

    constexpr float subCutoff = 150.0f;
}

//==============================================================================
// RBJ-Biquads

void BoomDsp::Biquad::peak (double sr, double hz, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2.0 * pi * clampHz (hz, sr) / sr, alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
    set (1 + alpha * A, -2 * c, 1 - alpha * A, 1 + alpha / A, -2 * c, 1 - alpha / A);
}

void BoomDsp::Biquad::lowShelf (double sr, double hz, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2.0 * pi * clampHz (hz, sr) / sr, c = std::cos (w);
    const double alpha = std::sin (w) / (2.0 * q), sa = 2.0 * std::sqrt (A) * alpha;
    set (A * ((A + 1) - (A - 1) * c + sa), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sa),
         (A + 1) + (A - 1) * c + sa, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sa);
}

void BoomDsp::Biquad::highShelf (double sr, double hz, double q, double db)
{
    const double A = std::pow (10.0, db / 40.0), w = 2.0 * pi * clampHz (hz, sr) / sr, c = std::cos (w);
    const double alpha = std::sin (w) / (2.0 * q), sa = 2.0 * std::sqrt (A) * alpha;
    set (A * ((A + 1) + (A - 1) * c + sa), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sa),
         (A + 1) - (A - 1) * c + sa, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sa);
}

void BoomDsp::Biquad::lowPass (double sr, double hz, double q)
{
    const double w = 2.0 * pi * clampHz (hz, sr) / sr, alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
    set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
}

void BoomDsp::Biquad::highPass (double sr, double hz, double q)
{
    const double w = 2.0 * pi * clampHz (hz, sr) / sr, alpha = std::sin (w) / (2.0 * q), c = std::cos (w);
    set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
}

//==============================================================================

void BoomDsp::prepare (double sampleRate, int maxBlockSize, int)
{
    sr = sampleRate;
    dry.setSize (2, jmax (1, maxBlockSize), false, false, true);

    for (auto* s : { &inGain, &outGain, &mixS, &punchS, &subS, &heatS, &sizzleS, &clipDriveS, &clipOnS, &widthS,
                     &widthValS, &monoS, &filterS, &invertS, &ceilingS })
        s->reset (sr, 0.03);

    for (auto* s : { &boostDbS, &boostHzS, &bodyDbS, &lowDbS, &midDbS, &highDbS, &tiltDbS, &airDbS, &hpHzS, &lpHzS, &widthHzS })
        s->reset (sr, 0.05);

    reset();
}

void BoomDsp::reset()
{
    // Startwerte = neutral; die ersten Settings werden in process() ohne Rampe übernommen
    inGain.setCurrentAndTargetValue (1.0f);   outGain.setCurrentAndTargetValue (1.0f);
    mixS.setCurrentAndTargetValue (1.0f);     invertS.setCurrentAndTargetValue (1.0f);
    clipDriveS.setCurrentAndTargetValue (1.0f); widthValS.setCurrentAndTargetValue (1.0f);
    ceilingS.setCurrentAndTargetValue (1.0f);
    for (auto* s : { &punchS, &subS, &heatS, &sizzleS, &clipOnS, &widthS, &monoS, &filterS,
                     &boostDbS, &bodyDbS, &lowDbS, &midDbS, &highDbS, &tiltDbS, &airDbS })
        s->setCurrentAndTargetValue (0.0f);
    boostHzS.setCurrentAndTargetValue (55.0f); hpHzS.setCurrentAndTargetValue (20.0f);
    lpHzS.setCurrentAndTargetValue (20000.0f); widthHzS.setCurrentAndTargetValue (120.0f);

    for (auto* b : { &boostBell, &boostShelf, &bodyBell, &airShelf, &sizzleHp1, &sizzleHp2, &hp, &lp, &tiltLow, &tiltHigh,
                     &eqLow, &eqMid, &eqHigh, &widthHp1, &widthHp2, &heatDc, &subLp1, &subLp2 })
        b->clear();

    envFast = envSlow = 0.0f;
    subEnv = subPhase = subHz = subLast = 0.0f;
    subSinceCrossing = 0;
    agIn = agOut = 0.0f;
    agGain = 1.0f;
    filterCounter = 0;
    firstBlock = true;
    lastHeatDrive = -1.0f;
    lastHeatMode = -1;
    detectedHz.store (0.0f);
    autoGainDb.store (0.0f);
}

void BoomDsp::updateFilters (const Settings& s)
{
    const float boostDb = boostDbS.skip (updateInterval), f = boostHzS.skip (updateInterval);
    switch (s.boostMode)
    {
        case kick2:
            boostBell.peak (sr, f, 2.2, boostDb);
            boostShelf.peak (sr, 2.0 * f, 1.5, 0.35 * boostDb);       // Knack der ersten Oberwelle
            break;
        case eightOhEight:
            boostBell.peak (sr, f, 0.8, 0.7 * boostDb);
            boostShelf.lowShelf (sr, 1.6 * f, 0.7, 0.5 * boostDb);    // breites Fundament darunter
            break;
        case subMode:
            boostBell.peak (sr, f, 0.7, 0.0);
            boostShelf.lowShelf (sr, 1.4 * f, 0.6, boostDb);
            break;
        default:   // Kick 1
            boostBell.peak (sr, f, 1.0, boostDb);
            boostShelf.peak (sr, 2.0 * f, 1.0, 0.0);
            break;
    }

    bodyBell.peak (sr, bodyHzFor (s.style), 0.9, bodyDbS.skip (updateInterval));
    airShelf.highShelf (sr, s.style == fat ? 7000.0 : 9500.0, 0.7, airDbS.skip (updateInterval));

    const double sizzleHz = s.sizzleMode == crisp ? 5000.0 : 3500.0;
    sizzleHp1.highPass (sr, sizzleHz, 0.7071);
    sizzleHp2.highPass (sr, sizzleHz, 0.7071);

    hp.highPass (sr, hpHzS.skip (updateInterval), 0.7071);
    lp.lowPass (sr, lpHzS.skip (updateInterval), 0.7071);
    const float tilt = tiltDbS.skip (updateInterval);
    tiltLow.lowShelf (sr, 700.0, 0.5, -0.5 * tilt);
    tiltHigh.highShelf (sr, 700.0, 0.5, 0.5 * tilt);

    eqLow.lowShelf (sr, s.lowHz, 0.7071, lowDbS.skip (updateInterval));
    eqMid.peak (sr, s.midHz, 1.0, midDbS.skip (updateInterval));
    eqHigh.highShelf (sr, s.highHz, 0.7071, highDbS.skip (updateInterval));

    const float wHz = widthHzS.skip (updateInterval);
    widthHp1.highPass (sr, wHz, 0.7071);   // zwei Butterworth = Linkwitz-Riley 24 dB/Okt.
    widthHp2.highPass (sr, wHz, 0.7071);

    heatDc.highPass (sr, 8.0, 0.7071);
    subLp1.lowPass (sr, subCutoff, 0.7071);
    subLp2.lowPass (sr, subCutoff, 0.7071);

    // Heat-Ausgleich: Effektivwert eines Sinus mit -12 dBFS nach der Kennlinie (ohne Gleichanteil) wieder auf den
    // Eingangswert bringen, damit Heat vor allem färbt und nicht lauter macht. Nur neu rechnen, wenn sich etwas ändert.
    const float d = 1.0f + 15.0f * heatS.getCurrentValue();
    if (d != lastHeatDrive || s.heatMode != lastHeatMode)
    {
        lastHeatDrive = d;
        lastHeatMode = s.heatMode;
        constexpr int points = 32;
        float sum = 0.0f, sumSq = 0.0f;
        for (int k = 0; k < points; ++k)
        {
            const float v = heatShape (s.heatMode, 0.25f * d * std::sin (MathConstants<float>::twoPi * ((float) k + 0.5f) / (float) points));
            sum += v;
            sumSq += v * v;
        }
        const float mean = sum / (float) points;
        const float rmsOut = std::sqrt (jmax (1.0e-12f, sumSq / (float) points - mean * mean));
        heatComp = jlimit (0.05f, 2.0f, (0.25f * 0.70710678f) / rmsOut);
    }
}

float BoomDsp::processSub (float mono) noexcept
{
    const float x = subLp2.process (subLp1.process (mono, 0), 0);

    // Hüllkurve des Grundton-Bereichs
    const float a = std::abs (x);
    const float atk = std::exp (-1.0f / (0.001f * (float) sr)), rel = std::exp (-1.0f / (0.08f * (float) sr));
    subEnv = a > subEnv ? a + (subEnv - a) * atk : subEnv * rel;

    // Grundton über steigende Nulldurchgänge (Sub-Sample genau), 25..250 Hz
    ++subSinceCrossing;
    if (subLast <= 0.0f && x > 0.0f && subEnv > 1.0e-4f && subSinceCrossing > (int) (sr / 250.0))
    {
        const float frac = subLast / (subLast - x);                       // Anteil des letzten Samples vor dem Nulldurchgang
        const float period = (float) subSinceCrossing - (1.0f - frac);
        const float hz = (float) sr / jmax (1.0f, period);

        if (hz >= 25.0f && hz <= 250.0f)
        {
            subHz = subHz <= 0.0f ? hz : subHz + 0.5f * (hz - subHz);

            // Phase nachziehen: Der Nulldurchgang im gefilterten Signal kam um den Filterverzug zu spät
            const bool octave = currentOctave;
            const float lag = lowpassLagCycles (subHz, subCutoff) * (octave ? 0.5f : 1.0f);
            const float since = (1.0f - frac) * (octave ? subHz * 0.5f : subHz) / (float) sr;
            float target = lag + since;
            float err = target - subPhase;
            if (octave)
                err = err - 0.5f * std::round (err * 2.0f);                // Oktave tiefer: nächste der zwei Lagen
            else
                err = err - std::round (err);
            subPhase += 0.3f * err;
        }
        subSinceCrossing = 0;
    }
    else if (subSinceCrossing > (int) (sr / 20.0))   // 50 ms ohne Durchgang: kein Grundton mehr
    {
        subHz = 0.0f;
        subSinceCrossing = (int) (sr / 20.0);
    }
    subLast = x;

    if (subHz <= 0.0f)
        return 0.0f;

    subPhase += (currentOctave ? 0.5f * subHz : subHz) / (float) sr;
    subPhase -= std::floor (subPhase);
    return subEnv * std::sin (MathConstants<float>::twoPi * subPhase);
}

void BoomDsp::process (AudioBuffer<float>& buffer, const Settings& s)
{
    const int numChannels = jmin (2, buffer.getNumChannels()), n = buffer.getNumSamples();
    if (numChannels == 0 || n == 0)
        return;

    if (dry.getNumSamples() < n)
        dry.setSize (2, n, false, false, true);
    for (int ch = 0; ch < numChannels; ++ch)
        dry.copyFrom (ch, 0, buffer, ch, 0, n);

    //--- Ziele -------------------------------------------------------------------------------
    const float m = jlimit (0.0f, 1.0f, s.magnitude);
    auto amt = [m] (bool on, float v) { return on ? jlimit (0.0f, 1.0f, v) * m : 0.0f; };

    inGain.setTargetValue (dbToGain (s.inputDb));
    outGain.setTargetValue (dbToGain (s.outputDb));
    mixS.setTargetValue (jlimit (0.0f, 1.0f, s.mix));
    invertS.setTargetValue (s.invert ? -1.0f : 1.0f);
    punchS.setTargetValue (amt (s.punchOn, s.punch));
    boostDbS.setTargetValue (amt (s.boostOn, s.boost) * boostMaxDb);
    boostHzS.setTargetValue (s.boostHz);
    subS.setTargetValue (amt (s.subOn, s.sub));
    bodyDbS.setTargetValue (amt (s.bodyOn, s.body) * 9.0f);
    heatS.setTargetValue (amt (s.heatOn, s.heat));
    sizzleS.setTargetValue (s.sizzleMode == air ? 0.0f : amt (s.sizzleOn, s.sizzle));
    airDbS.setTargetValue (s.sizzleMode == air ? amt (s.sizzleOn, s.sizzle) * 10.0f : 0.0f);
    filterS.setTargetValue (s.filterOn ? m : 0.0f);
    hpHzS.setTargetValue (s.hpHz);
    lpHzS.setTargetValue (s.lpHz);
    tiltDbS.setTargetValue (s.tiltDb);
    lowDbS.setTargetValue (s.eqOn ? s.lowDb * m : 0.0f);
    midDbS.setTargetValue (s.eqOn ? s.midDb * m : 0.0f);
    highDbS.setTargetValue (s.eqOn ? s.highDb * m : 0.0f);
    widthS.setTargetValue (s.widthOn ? m : 0.0f);
    widthValS.setTargetValue (jlimit (0.0f, 2.0f, s.width));
    monoS.setTargetValue (s.bassMono ? 1.0f : 0.0f);
    widthHzS.setTargetValue (s.widthHz);
    clipOnS.setTargetValue (s.clipOn ? 1.0f : 0.0f);
    clipDriveS.setTargetValue (dbToGain (amt (s.clipOn, s.clip) * 24.0f));
    ceilingS.setTargetValue (dbToGain (jmin (0.0f, s.ceilingDb)));

    if (firstBlock)
    {
        for (auto* sm : { &inGain, &outGain, &mixS, &invertS, &punchS, &boostDbS, &boostHzS, &subS, &bodyDbS, &heatS, &sizzleS,
                          &airDbS, &filterS, &hpHzS, &lpHzS, &tiltDbS, &lowDbS, &midDbS, &highDbS, &widthS, &widthValS,
                          &monoS, &widthHzS, &clipOnS, &clipDriveS, &ceilingS })
            sm->setCurrentAndTargetValue (sm->getTargetValue());
        firstBlock = false;
        filterCounter = 0;
    }

    currentOctave = s.subOctave;

    const float fastRel = s.style == fat ? 0.06f : 0.025f, slowAtk = s.style == fat ? 0.025f : 0.012f;
    const float cFastA = std::exp (-1.0f / (0.0003f * (float) sr)), cFastR = std::exp (-1.0f / (fastRel * (float) sr));
    const float cSlowA = std::exp (-1.0f / (slowAtk * (float) sr)), cSlowR = std::exp (-1.0f / (0.2f * (float) sr));
    const float cAg = std::exp (-1.0f / (0.4f * (float) sr)), cAgGain = std::exp (-1.0f / (0.05f * (float) sr));

    float maxClipDb = 0.0f, maxPunch = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        if (filterCounter <= 0)
        {
            updateFilters (s);
            filterCounter = updateInterval;
        }
        --filterCounter;

        const float gIn = inGain.getNextValue();
        float x[2];
        for (int ch = 0; ch < numChannels; ++ch)
            x[ch] = buffer.getSample (ch, i) * gIn;
        if (numChannels == 1)
            x[1] = x[0];

        const float mono = 0.5f * (x[0] + x[1]);

        //--- Punch: Einschwingen über den Abstand schneller zu langsamer Hüllkurve anheben ----------
        const float a = std::abs (mono);
        envFast = a > envFast ? a + (envFast - a) * cFastA : envFast * cFastR;
        envSlow = a > envSlow ? a + (envSlow - a) * cSlowA : envSlow * cSlowR;
        const float transDb = jlimit (0.0f, 18.0f, 20.0f * std::log10 ((envFast + 1.0e-6f) / (envSlow + 1.0e-6f)));
        const float tr01 = transDb / 18.0f;
        maxPunch = jmax (maxPunch, tr01);

        const float punch = punchS.getNextValue();
        const float punchGain = dbToGain (jmin (12.0f, punch * transDb));

        //--- Sub-Generator (mono) ----------------------------------------------------------------
        const float subAmt = subS.getNextValue();
        const float sub = processSub (mono) * subAmt;

        const float heat = heatS.getNextValue();
        const float heatWet = jmin (1.0f, heat * 3.0f), drive = 1.0f + 15.0f * heat;
        const float sizzle = sizzleS.getNextValue();
        const float filt = filterS.getNextValue();

        for (int ch = 0; ch < 2; ++ch)
        {
            float v = x[ch] * punchGain;
            v = boostShelf.process (boostBell.process (v, ch), ch);
            v += sub;
            v = bodyBell.process (v, ch);

            // Heat: nur der Unterschied zum Original läuft durch den DC-Filter -> bei 0 % exakt neutral
            const float sat = heatShape (s.heatMode, v * drive) * heatComp;
            v += heatWet * heatDc.process (sat - v, ch);

            // Sizzle
            v = airShelf.process (v, ch);
            const float h = sizzleHp2.process (sizzleHp1.process (v, ch), ch);
            if (s.sizzleMode == grit)
                v += sizzle * 0.3f * std::tanh (h * 5.0f);
            else if (s.sizzleMode == crisp)
                v += sizzle * 2.0f * tr01 * h;

            // Filter (über Magnitude/Schalter überblendet)
            const float f = tiltHigh.process (tiltLow.process (lp.process (hp.process (v, ch), ch), ch), ch);
            v += filt * (f - v);

            // EQ
            v = eqHigh.process (eqMid.process (eqLow.process (v, ch), ch), ch);
            x[ch] = v;
        }

        //--- Width: Seite oberhalb der Frequenz verbreitern, darunter (Bass-Mono) entfernen --------------
        {
            const float k = widthS.getNextValue(), w = widthValS.getNextValue(), mo = monoS.getNextValue();
            const float mid = 0.5f * (x[0] + x[1]), side = 0.5f * (x[0] - x[1]);
            const float hs = widthHp2.process (widthHp1.process (side, 0), 0);
            const float target = (side + mo * (hs - side)) * w;
            const float side2 = side + k * (target - side);
            x[0] = mid + side2;
            x[1] = mid - side2;
        }

        //--- Mix, Auto-Gain, Output, Polarität ----------------------------------------------------------
        const float mix = mixS.getNextValue();
        const float d0 = dry.getSample (0, i), d1 = numChannels > 1 ? dry.getSample (1, i) : d0;
        x[0] = d0 + mix * (x[0] - d0);
        x[1] = d1 + mix * (x[1] - d1);

        float agTarget = 1.0f;
        if (s.autoGain)
        {
            const float pin = 0.5f * (d0 * d0 + d1 * d1), pout = 0.5f * (x[0] * x[0] + x[1] * x[1]);
            agIn = pin + (agIn - pin) * cAg;
            agOut = pout + (agOut - pout) * cAg;
            agTarget = (agIn > 1.0e-9f && agOut > 1.0e-9f) ? jlimit (0.125f, 8.0f, std::sqrt (agIn / agOut)) : agGain;
        }
        agGain = agTarget + (agGain - agTarget) * cAgGain;

        const float post = agGain * outGain.getNextValue() * invertS.getNextValue();

        //--- Clip: garantiert unter der Grenze, sobald eingeschaltet --------------------------------------
        const float clipOn = clipOnS.getNextValue(), driveC = clipDriveS.getNextValue(), c = ceilingS.getNextValue();
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float v = x[ch] * post;
            if (clipOn > 0.0f)
            {
                const float u = v * driveC, au = std::abs (u);
                float y;
                if (s.clipMode == hard)
                    y = jlimit (-c, c, u);
                else
                {
                    const float knee = 0.5f * c;
                    y = au <= knee ? u : std::copysign (knee + (c - knee) * std::tanh ((au - knee) / (c - knee)), u);
                }
                if (au > std::abs (y) && std::abs (y) > 0.0f)
                    maxClipDb = jmax (maxClipDb, 20.0f * std::log10 (au / std::abs (y)) * clipOn);
                v = clipOn >= 1.0f ? y : v + clipOn * (y - v);
            }
            buffer.setSample (ch, i, v);
        }
    }

    // Denormale/Restwerte nach Stille
    if (std::abs (subEnv) < 1.0e-20f) subEnv = 0.0f;

    if (maxClipDb > clipDb.load())   clipDb.store (maxClipDb);
    if (maxPunch > punchActivity.load()) punchActivity.store (maxPunch);
    detectedHz.store (subHz);
    autoGainDb.store (20.0f * std::log10 (jmax (1.0e-6f, agGain)));
}
