// Messprogramm für FH Boom - läuft im Release-CI, Release nur wenn alles grün ist.
#include "BoomDsp.h"
#include "PbTest.h"

using namespace pbtest;

namespace
{
    constexpr double sr = 48000.0;

    Buffer run (Buffer x, const BoomDsp::Settings& s, BoomDsp* keep = nullptr)
    {
        BoomDsp local;
        auto& dsp = keep != nullptr ? *keep : local;
        dsp.prepare (sr, 512, 2);
        // in Blöcken wie im Host
        for (int start = 0; start < x.getNumSamples(); start += 512)
        {
            const int n = juce::jmin (512, x.getNumSamples() - start);
            Buffer view (x.getArrayOfWritePointers(), 2, start, n);
            dsp.process (view, s);
        }
        return x;
    }

    /** Verstärkung bei einer Frequenz (dB), gemessen mit einem leisen Sinus (linearer Bereich). */
    float gainAt (const BoomDsp::Settings& s, double hz)
    {
        const auto x = sine (hz, 1.0, sr, 0.05f);
        const auto y = run (x, s);
        const int start = 24000, len = 24000;
        return toDb (magnitudeAt (y, hz, sr, 0, start, len)) - toDb (magnitudeAt (x, hz, sr, 0, start, len));
    }

    /** Kick-artiges Signal: Sinus mit fallender Tonhöhe (120 -> 50 Hz) und Klick, alle 0,5 s. */
    Buffer kick (double seconds, float amp = 0.7f)
    {
        auto b = silence (seconds, sr);
        const int period = (int) (0.5 * sr);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = (double) (i % period) / sr;
            const double f = 50.0 + 70.0 * std::exp (-t * 30.0);
            // Phase: Integral von f
            const double phase = juce::MathConstants<double>::twoPi * (50.0 * t + 70.0 / 30.0 * (1.0 - std::exp (-t * 30.0)));
            const float v = amp * (float) (std::sin (phase) * std::exp (-t * 6.0) + 0.3 * std::exp (-t * 400.0));
            juce::ignoreUnused (f);
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        return b;
    }

    BoomDsp::Settings everythingOn()
    {
        BoomDsp::Settings s;
        s.punch = s.boost = s.sub = s.body = s.heat = s.sizzle = s.clip = 1.0f;
        s.widthOn = s.clipOn = s.filterOn = true;
        s.width = 2.0f;
        s.hpHz = 200.0f; s.lpHz = 3000.0f; s.tiltDb = 6.0f;
        s.lowDb = 12.0f; s.midDb = -12.0f; s.highDb = 12.0f;
        s.heatMode = BoomDsp::fold;
        s.sizzleMode = BoomDsp::grit;
        return s;
    }
}

int main()
{
    Report r ("FH Boom");

    // 1) Grundzustand: unverändert, Latenz 0
    {
        auto x = impulse (2048, 100);
        x = run (x, {});
        r.check (indexOfPeak (x) == 100 && near (x.getSample (0, 100), 1.0f, 1.0e-4f),
                 "Grundzustand: Impuls unverändert an Stelle 100 (Latenz 0 Samples)");
    }

    // 2) Magnitude 0 = unbearbeitet, auch wenn alle Module voll aufgedreht sind
    {
        auto s = everythingOn();
        s.magnitude = 0.0f;
        auto x = noise (1.0, sr, 0.25f, 2, 5);   // unter der Clip-Grenze
        auto y = run (x, s);
        float diff = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < x.getNumSamples(); ++i)
                diff = juce::jmax (diff, std::abs (y.getSample (ch, i) - x.getSample (ch, i)));
        r.check (diff < 1.0e-4f, "Magnitude 0 % bei allen Modulen voll: unbearbeitet (Abweichung " + fmt (toDb (diff), 1) + " dBFS)");

        // Gegenprobe: Magnitude 100 % ändert das Signal deutlich
        s.magnitude = 1.0f;
        auto z = run (x, s);
        float diff2 = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff2 = juce::jmax (diff2, std::abs (z.getSample (0, i) - x.getSample (0, i)));
        r.check (diff2 > 0.05f, "Gegenprobe Magnitude 100 %: Signal geändert");

        // Magnitude 50 % liegt dazwischen (Boost bei 55 Hz)
        BoomDsp::Settings b;
        b.boost = 1.0f;
        b.magnitude = 0.5f;
        const float half = gainAt (b, 55.0);
        r.check (near (half, 0.5f * BoomDsp::boostMaxDb, 0.5f), "Magnitude 50 %: Boost hebt um " + fmt (half) + " dB (soll 6,0)");
    }

    // 3) Boost hebt die eingestellte Frequenz an
    for (float hz : { 40.0f, 55.0f, 80.0f, 150.0f })
    {
        BoomDsp::Settings s;
        s.boost = 1.0f;
        s.boostHz = hz;
        const float atF = gainAt (s, hz), far = gainAt (s, hz * 12.0);
        r.check (near (atF, BoomDsp::boostMaxDb, 0.5f) && std::abs (far) < 0.5f,
                 "Boost Kick 1 bei " + fmt (hz, 0) + " Hz: +" + fmt (atF) + " dB, bei " + fmt (hz * 12.0f, 0) + " Hz " + fmt (far) + " dB");
    }
    {
        const char* names[] = { "Kick 2", "808", "Sub" };
        for (int mode = 1; mode <= 3; ++mode)
        {
            BoomDsp::Settings s;
            s.boost = 1.0f;
            s.boostHz = 50.0f;
            s.boostMode = mode;
            const float atF = gainAt (s, 50.0), far = gainAt (s, 1000.0);
            r.check (atF > 0.5f * BoomDsp::boostMaxDb && std::abs (far) < 0.5f,
                     juce::String ("Boost ") + names[mode - 1] + " bei 50 Hz: +" + fmt (atF) + " dB, bei 1 kHz " + fmt (far) + " dB");
        }
        BoomDsp::Settings s;
        s.boost = 1.0f;
        s.boostOn = false;
        r.check (std::abs (gainAt (s, 55.0)) < 0.01f, "Boost ausgeschaltet: 0 dB");
    }

    // 4) Body hebt die Mitten-Glocke
    {
        BoomDsp::Settings s;
        s.body = 1.0f;
        const float g = gainAt (s, BoomDsp::bodyHzFor (BoomDsp::tight));
        r.check (near (g, 9.0f, 0.5f), "Body 100 % (Tight): +" + fmt (g) + " dB bei 210 Hz (soll 9)");
    }

    // 5) Sub-Generator: erkennt den Grundton und mischt ihn (bzw. eine Oktave tiefer) dazu
    {
        BoomDsp dsp;
        BoomDsp::Settings s;
        s.sub = 1.0f;
        auto x = sine (60.0, 1.0, sr, 0.3f);
        auto y = run (x, s, &dsp);
        const float hz = dsp.getDetectedHz();
        const float gain = toDb (magnitudeAt (y, 60.0, sr, 0, 24000, 24000)) - toDb (magnitudeAt (x, 60.0, sr, 0, 24000, 24000));
        r.check (near (hz, 60.0f, 0.5f), "Sub erkennt Grundton " + fmt (hz) + " Hz (soll 60)");
        r.check (gain > 4.0f, "Sub 1:1 phasenrichtig dazugemischt: +" + fmt (gain) + " dB bei 60 Hz");

        BoomDsp dsp2;
        s.subOctave = true;
        auto y2 = run (x, s, &dsp2);
        const float sub30 = toDb (magnitudeAt (y2, 30.0, sr, 0, 24000, 24000));
        r.check (sub30 > -16.0f, "Sub -1 Oktave: 30 Hz erscheint mit " + fmt (sub30) + " dBFS");

        // Kick mit fallender Tonhöhe: endet bei ca. 50 Hz
        BoomDsp dsp3;
        s.subOctave = false;
        auto k = run (kick (1.0), s, &dsp3);
        juce::ignoreUnused (k);
        const float hzK = dsp3.getDetectedHz();
        r.check (hzK == 0.0f || (hzK > 40.0f && hzK < 130.0f), "Sub auf Kick: " + fmt (hzK) + " Hz (Ausklang ca. 50 Hz oder still)");
    }

    // 6) Width: unterhalb der Bass-Mono-Frequenz mono, darüber breiter
    {
        BoomDsp::Settings s;
        s.widthOn = true;
        s.width = 2.0f;
        s.widthHz = 150.0f;
        s.bassMono = true;
        auto x = noise (2.0, sr, 0.3f, 2, 9);   // L und R unabhängig
        auto y = run (x, s);
        auto sideAt = [] (const Buffer& b, double hz)
        {
            Buffer side (1, b.getNumSamples());
            for (int i = 0; i < b.getNumSamples(); ++i)
                side.setSample (0, i, 0.5f * (b.getSample (0, i) - b.getSample (1, i)));
            return toDb (magnitudeAt (side, hz, sr, 0, 24000, 72000));
        };
        const float low = sideAt (y, 40.0) - sideAt (x, 40.0), high = sideAt (y, 3000.0) - sideAt (x, 3000.0);
        // mit Rauschen grob (Leckage des Goertzel-Filters), genau misst der Sinus-Test darunter
        r.check (low < -20.0f, "Width Bass-Mono 150 Hz: Seite bei 40 Hz (Rauschen) " + fmt (low, 1) + " dB (mono)");
        r.check (near (high, 6.02f, 0.5f), "Width 200 %: Seite bei 3 kHz +" + fmt (high) + " dB (soll +6)");

        // Mono-Bass mit Sinus: L und R gleich
        BoomDsp::Settings m;
        m.widthOn = true;
        m.widthHz = 200.0f;
        auto st = sine (50.0, 1.0, sr, 0.3f);
        for (int i = 0; i < st.getNumSamples(); ++i)
            st.setSample (1, i, -st.getSample (1, i));   // gegenphasig = reine Seite
        auto out = run (st, m);
        const float residual = toDb (peak (out, 24000, 24000) / 0.3f);
        r.check (residual < -30.0f, "Gegenphasiger 50-Hz-Bass wird mono (Rest " + fmt (residual, 1) + " dB)");
    }

    // 7) Clip: Grenze wird nie überschritten (Soft und Hard, mit Output +20 dB)
    for (int mode : { BoomDsp::soft, BoomDsp::hard })
        for (float ceiling : { -0.3f, -6.0f })
        {
            BoomDsp::Settings s;
            s.clipOn = true;
            s.clip = 1.0f;
            s.clipMode = mode;
            s.ceilingDb = ceiling;
            s.outputDb = 20.0f;
            s.punch = 1.0f;
            s.boost = 1.0f;
            auto y = run (kick (2.0, 1.0f), s);
            const float p = peakDb (y);
            r.check (p <= ceiling + 1.0e-3f, juce::String (mode == BoomDsp::soft ? "Clip Soft" : "Clip Hard") + ", Grenze "
                                                + fmt (ceiling, 1) + " dB: Spitze " + fmt (p) + " dBFS");
        }

    // 8) Punch hebt den Anschlag an, der Ausklang bleibt
    {
        BoomDsp::Settings s;
        s.punch = 1.0f;
        auto x = kick (1.0);
        auto y = run (x, s);
        const float attack = peakDb (y, 0, 480) - peakDb (x, 0, 480);
        const float tail = rmsDb (y, 12000, 4800) - rmsDb (x, 12000, 4800);
        r.check (attack > 3.0f && std::abs (tail) < 1.0f, "Punch: Anschlag +" + fmt (attack) + " dB, Ausklang " + fmt (tail) + " dB");
    }

    // 9) Heat färbt, ohne den Pegel stark zu ändern; alle Modi endlich
    for (int mode = 0; mode < 4; ++mode)
    {
        BoomDsp::Settings s;
        s.heat = 0.5f;
        s.heatMode = mode;
        auto x = sine (100.0, 1.0, sr, 0.25f);
        auto y = run (x, s);
        const float level = rmsDb (y, 24000, 24000) - rmsDb (x, 24000, 24000);
        const float h3 = toDb (magnitudeAt (y, 300.0, sr, 0, 24000, 24000) / magnitudeAt (y, 100.0, sr, 0, 24000, 24000));
        const char* names[] = { "Tube", "Tape", "Fuzz", "Fold" };
        r.check (allFinite (y) && std::abs (level) < 2.0f && h3 > -60.0f,
                 juce::String ("Heat ") + names[mode] + " 50 %: Pegel " + fmt (level) + " dB, 3. Oberton " + fmt (h3, 1) + " dB");
    }

    // 10) Sizzle Air hebt die Höhen, lässt den Bass
    {
        BoomDsp::Settings s;
        s.sizzle = 1.0f;
        const float hi = gainAt (s, 16000.0), lo = gainAt (s, 100.0);
        r.check (hi > 7.0f && std::abs (lo) < 0.3f, "Sizzle Air: 16 kHz +" + fmt (hi) + " dB, 100 Hz " + fmt (lo) + " dB");
    }

    // 11) Filter und EQ
    {
        BoomDsp::Settings s;
        s.filterOn = true;
        s.hpHz = 200.0f;
        s.lpHz = 5000.0f;
        const float a = gainAt (s, 200.0), b = gainAt (s, 5000.0), c = gainAt (s, 1000.0), d = gainAt (s, 50.0);
        r.check (near (a, -3.0f, 0.5f) && near (b, -3.0f, 0.5f) && std::abs (c) < 0.6f && d < -20.0f,
                 "Filter HP 200/LP 5000: " + fmt (a) + " / " + fmt (b) + " dB an den Ecken, 1 kHz " + fmt (c) + ", 50 Hz " + fmt (d, 1));

        BoomDsp::Settings e;
        e.midDb = 9.0f;
        e.midHz = 1000.0f;
        e.lowDb = -6.0f;
        e.lowHz = 100.0f;
        const float m = gainAt (e, 1000.0), l = gainAt (e, 25.0);
        r.check (near (m, 9.0f, 0.3f) && near (l, -6.0f, 0.5f), "EQ Mid +9 dB bei 1 kHz: " + fmt (m) + " dB, Low Shelf -6: " + fmt (l) + " dB");
    }

    // 12) Mix 0 = trocken, Polarität, Input/Output
    {
        auto s = everythingOn();
        s.clipOn = false;
        s.mix = 0.0f;
        auto x = noise (0.5, sr, 0.3f, 2, 11);
        auto y = run (x, s);
        float diff = 0.0f;
        for (int i = 0; i < x.getNumSamples(); ++i)
            diff = juce::jmax (diff, std::abs (y.getSample (0, i) - x.getSample (0, i)));
        r.check (diff < 1.0e-5f, "Mix 0 %: trocken (Abweichung " + fmt (toDb (diff), 1) + " dBFS)");

        BoomDsp::Settings p;
        p.invert = true;
        p.outputDb = -6.0f;
        auto z = run (impulse (4096, 2000), p);
        r.check (near (z.getSample (0, 2000), -0.501f, 0.003f), "Polarität gedreht und Output -6 dB: " + fmt (z.getSample (0, 2000), 3));
    }

    // 13) Auto-Gain gleicht den Pegel an den Eingang an
    {
        BoomDsp::Settings s;
        s.boost = 1.0f;
        s.boostHz = 100.0f;
        s.inputDb = 6.0f;
        s.autoGain = true;
        auto x = sine (100.0, 3.0, sr, 0.1f);
        auto y = run (x, s);
        const float diff = rmsDb (y, 96000, 48000) - rmsDb (x, 96000, 48000);
        r.check (std::abs (diff) < 0.5f, "Auto-Gain: nach +18 dB Bearbeitung " + fmt (diff) + " dB zum Eingang");
    }

    // 14) Stille bleibt still, keine NaN bei Extremwerten, keine Sprünge beim Drehen
    {
        auto s = everythingOn();
        s.inputDb = 20.0f;
        s.outputDb = 20.0f;
        s.autoGain = true;
        auto x = run (silence (1.0, sr), s);
        r.check (peak (x) == 0.0f, "Stille bleibt still (alle Module voll)");

        auto n = run (noise (1.0, sr, 1.0f, 2, 3), s);
        r.check (allFinite (n), "Lautes Rauschen, alles voll: keine NaN/Inf");

        auto k = run (kick (1.0, 1.0f), s);
        r.check (allFinite (k), "Kick bei +20 dB in/out: keine NaN/Inf");

        // Regler mitten im Signal von 0 auf 100 %: kein Knacken
        BoomDsp dsp;
        dsp.prepare (sr, 512, 2);
        auto sig = sine (200.0, 1.0, sr, 0.2f);
        BoomDsp::Settings a, b;
        b.punch = 0.5f; b.boost = 1.0f; b.body = 1.0f; b.heat = 0.3f; b.lowDb = 6.0f; b.mix = 0.5f;
        for (int start = 0; start < sig.getNumSamples(); start += 512)
        {
            Buffer view (sig.getArrayOfWritePointers(), 2, start, juce::jmin (512, sig.getNumSamples() - start));
            dsp.process (view, start < 24000 ? a : b);
        }
        const float step = maxStep (sig);
        r.check (step < 0.12f, "Reglersprung mitten im Signal: größter Schritt " + fmt (step, 3));

        // Mono-Puffer
        BoomDsp mono;
        mono.prepare (sr, 512, 1);
        auto m1 = noise (0.3, sr, 0.3f, 1, 2);
        mono.process (m1, everythingOn());
        r.check (allFinite (m1), "Mono-Puffer: läuft, keine NaN");
    }

    // 15) andere Abtastrate
    {
        BoomDsp dsp;
        dsp.prepare (96000.0, 256, 2);
        BoomDsp::Settings s;
        s.boost = 1.0f;
        s.boostHz = 55.0f;
        auto x = sine (55.0, 1.0, 96000.0, 0.05f);
        auto y = x;
        for (int start = 0; start < y.getNumSamples(); start += 256)
        {
            Buffer view (y.getArrayOfWritePointers(), 2, start, juce::jmin (256, y.getNumSamples() - start));
            dsp.process (view, s);
        }
        const float g = toDb (magnitudeAt (y, 55.0, 96000.0, 0, 48000, 48000)) - toDb (magnitudeAt (x, 55.0, 96000.0, 0, 48000, 48000));
        r.check (near (g, BoomDsp::boostMaxDb, 0.5f), "96 kHz: Boost bei 55 Hz +" + fmt (g) + " dB");
    }

    return r.finish();
}
