#include "BoomProcessor.h"
#include "BoomEditor.h"

using namespace juce;

BoomProcessor::BoomProcessor() : pb::Processor (createLayout()) {}

pb::Layout BoomProcessor::createLayout()
{
    pb::Layout l;

    // Global
    l.add (pb::dbParam ("input", "param.input", -20.0f, 20.0f, 0.0f));
    l.add (pb::dbParam ("output", "param.output", -20.0f, 20.0f, 0.0f));
    l.add (pb::percentParam ("mix", "param.mix", 1.0f));
    l.add (pb::boolParam ("invert", "param.invert", false));
    l.add (pb::choiceParam ("style", "param.style", { "Tight", "Fat" }, 0));
    l.add (pb::percentParam ("magnitude", "param.magnitude", 1.0f));
    l.add (pb::boolParam ("autoGain", "param.autoGain", false));

    // Module
    l.add (pb::percentParam ("punch", "param.punch", 0.0f));
    l.add (pb::boolParam ("punchOn", "param.punchOn", true));

    l.add (pb::percentParam ("boost", "param.boost", 0.0f));
    l.add (pb::hzParam ("boostHz", "param.boostHz", 20.0f, 1000.0f, 55.0f));
    l.add (pb::choiceParam ("boostMode", "param.boostMode", { "Kick 1", "Kick 2", "808", "Sub" }, 0));
    l.add (pb::boolParam ("boostOn", "param.boostOn", true));

    l.add (pb::percentParam ("sub", "param.sub", 0.0f));
    l.add (pb::boolParam ("subOct", "param.subOct", false));
    l.add (pb::boolParam ("subOn", "param.subOn", true));

    l.add (pb::percentParam ("body", "param.body", 0.0f));
    l.add (pb::boolParam ("bodyOn", "param.bodyOn", true));

    l.add (pb::percentParam ("heat", "param.heat", 0.0f));
    l.add (pb::choiceParam ("heatMode", "param.heatMode", { "Tube", "Tape", "Fuzz", "Fold" }, 0));
    l.add (pb::boolParam ("heatOn", "param.heatOn", true));

    l.add (pb::percentParam ("sizzle", "param.sizzle", 0.0f));
    l.add (pb::choiceParam ("sizzleMode", "param.sizzleMode", { "Air", "Grit", "Crisp" }, 0));
    l.add (pb::boolParam ("sizzleOn", "param.sizzleOn", true));

    l.add (pb::floatParam ("width", "param.width", 0.0f, 200.0f, 100.0f, "%", 100.0f, 0));
    l.add (pb::hzParam ("widthHz", "param.widthHz", 40.0f, 1000.0f, 120.0f));
    l.add (pb::boolParam ("bassMono", "param.bassMono", true));
    l.add (pb::boolParam ("widthOn", "param.widthOn", false));

    l.add (pb::percentParam ("clip", "param.clip", 0.0f));
    l.add (pb::choiceParam ("clipMode", "param.clipMode", { "Soft", "Hard" }, 0));
    l.add (pb::floatParam ("ceiling", "param.ceiling", -12.0f, 0.0f, -0.3f, "dB", 0.0f, 1));
    l.add (pb::boolParam ("clipOn", "param.clipOn", false));

    // Filter und EQ
    l.add (pb::boolParam ("filterOn", "param.filterOn", false));
    l.add (pb::hzParam ("hpHz", "param.hpHz", 20.0f, 2000.0f, 20.0f));
    l.add (pb::hzParam ("lpHz", "param.lpHz", 1000.0f, 20000.0f, 20000.0f));
    l.add (pb::floatParam ("tilt", "param.tilt", -6.0f, 6.0f, 0.0f, "dB", 0.0f, 1));

    l.add (pb::boolParam ("eqOn", "param.eqOn", true));
    l.add (pb::floatParam ("lowDb", "param.lowDb", -15.0f, 15.0f, 0.0f, "dB", 0.0f, 1));
    l.add (pb::hzParam ("lowHz", "param.lowHz", 20.0f, 500.0f, 60.0f));
    l.add (pb::floatParam ("midDb", "param.midDb", -15.0f, 15.0f, 0.0f, "dB", 0.0f, 1));
    l.add (pb::hzParam ("midHz", "param.midHz", 100.0f, 5000.0f, 400.0f));
    l.add (pb::floatParam ("highDb", "param.highDb", -15.0f, 15.0f, 0.0f, "dB", 0.0f, 1));
    l.add (pb::hzParam ("highHz", "param.highHz", 1500.0f, 20000.0f, 6000.0f));
    return l;
}

StringArray BoomProcessor::getEditorParameters() const
{
    return { "punch", "boost", "sub", "body", "heat", "sizzle", "width", "clip", "magnitude", "mix" };
}

AudioProcessorEditor* BoomProcessor::createEditor() { return new BoomEditor (*this); }

void BoomProcessor::prepareDsp (double newSampleRate, int maxBlockSize, int numChannels)
{
    dsp.prepare (newSampleRate, maxBlockSize, numChannels);

    const auto coeff = [newSampleRate] (double ms) { return (float) std::exp (-1.0 / (newSampleRate * ms * 0.001)); };
    hitAttF = coeff (0.5);  hitRelF = coeff (15.0);
    hitAttS = coeff (40.0); hitRelS = coeff (200.0);
    hitHoldSamples = (int) (newSampleRate * 0.07);
    hitFast = hitSlow = 0.0f;
    hitHold = 0;
}

void BoomProcessor::detectHits (const AudioBuffer<float>& buffer) noexcept
{
    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
    for (int i = 0; i < n; ++i)
    {
        float x = 0.0f;
        for (int c = 0; c < chans; ++c)
            x = jmax (x, std::abs (buffer.getSample (c, i)));

        hitFast = x + (x > hitFast ? hitAttF : hitRelF) * (hitFast - x);
        hitSlow = x + (x > hitSlow ? hitAttS : hitRelS) * (hitSlow - x);

        if (hitHold > 0)
            --hitHold;
        else if (hitFast > 0.02f && hitFast > 1.8f * hitSlow + 0.004f)
        {
            hitCount.fetch_add (1);
            hitHold = hitHoldSamples;
        }
    }
}

void BoomProcessor::processDsp (AudioBuffer<float>& buffer)
{
    BoomDsp::Settings s;
    s.inputDb = param ("input");
    s.outputDb = param ("output");
    s.mix = param ("mix");
    s.invert = param ("invert") > 0.5f;
    s.style = (int) param ("style");
    s.magnitude = param ("magnitude");
    s.autoGain = param ("autoGain") > 0.5f;

    s.punchOn = param ("punchOn") > 0.5f;   s.punch = param ("punch");
    s.boostOn = param ("boostOn") > 0.5f;   s.boost = param ("boost");  s.boostHz = param ("boostHz"); s.boostMode = (int) param ("boostMode");
    s.subOn = param ("subOn") > 0.5f;       s.sub = param ("sub");      s.subOctave = param ("subOct") > 0.5f;
    s.bodyOn = param ("bodyOn") > 0.5f;     s.body = param ("body");
    s.heatOn = param ("heatOn") > 0.5f;     s.heat = param ("heat");    s.heatMode = (int) param ("heatMode");
    s.sizzleOn = param ("sizzleOn") > 0.5f; s.sizzle = param ("sizzle"); s.sizzleMode = (int) param ("sizzleMode");
    s.widthOn = param ("widthOn") > 0.5f;   s.width = param ("width") / 100.0f; s.widthHz = param ("widthHz"); s.bassMono = param ("bassMono") > 0.5f;
    s.clipOn = param ("clipOn") > 0.5f;     s.clip = param ("clip");    s.clipMode = (int) param ("clipMode"); s.ceilingDb = param ("ceiling");
    s.filterOn = param ("filterOn") > 0.5f; s.hpHz = param ("hpHz");    s.lpHz = param ("lpHz"); s.tiltDb = param ("tilt");
    s.eqOn = param ("eqOn") > 0.5f;
    s.lowDb = param ("lowDb");   s.lowHz = param ("lowHz");
    s.midDb = param ("midDb");   s.midHz = param ("midHz");
    s.highDb = param ("highDb"); s.highHz = param ("highHz");

    // Anzeige: Anschläge am Eingang und Host-Position (Lauflicht in 16teln). Ändert das Signal nicht.
    detectHits (buffer);
    double bpm = 120.0, ppq = -1.0;
    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = jlimit (30.0, 300.0, *b);
            if (pos->getIsPlaying())
                if (auto q = pos->getPpqPosition()) ppq = jmax (0.0, *q);
        }
    hostBpm.store (bpm);
    hostPpq.store (ppq);

    dsp.process (buffer, s);
}

//==============================================================================
// Presets: nur Abweichungen vom Grundzustand. Prozentwerte 0..1, sonst Anzeige-Einheit.

const std::vector<BoomProcessor::Preset>& BoomProcessor::presets()
{
    static const std::vector<Preset> list {
        { "Init", {} },
        { "Kick Punch", { { "punch", 0.45f }, { "boost", 0.5f }, { "boostHz", 55.0f }, { "body", 0.25f },
                          { "heat", 0.2f }, { "sizzle", 0.25f }, { "sizzleMode", 2.0f },
                          { "clipOn", 1.0f }, { "clip", 0.25f } } },
        { "Kick Thump", { { "style", 1.0f }, { "punch", 0.25f }, { "boost", 0.6f }, { "boostHz", 48.0f }, { "boostMode", 1.0f },
                          { "sub", 0.3f }, { "heat", 0.25f }, { "heatMode", 1.0f }, { "clipOn", 1.0f }, { "clip", 0.2f } } },
        { "808 Round",  { { "style", 1.0f }, { "boost", 0.45f }, { "boostHz", 45.0f }, { "boostMode", 2.0f }, { "sub", 0.4f },
                          { "heat", 0.35f }, { "heatMode", 1.0f }, { "widthOn", 1.0f }, { "widthHz", 150.0f },
                          { "clipOn", 1.0f }, { "clip", 0.3f } } },
        { "808 Dirt",   { { "boost", 0.3f }, { "boostHz", 50.0f }, { "boostMode", 2.0f }, { "heat", 0.6f }, { "heatMode", 2.0f },
                          { "filterOn", 1.0f }, { "lpHz", 9000.0f }, { "clipOn", 1.0f }, { "clip", 0.5f }, { "clipMode", 1.0f },
                          { "autoGain", 1.0f } } },
        { "808 Sub Oct",{ { "sub", 0.5f }, { "subOct", 1.0f }, { "boost", 0.2f }, { "boostHz", 40.0f }, { "boostMode", 3.0f },
                          { "clipOn", 1.0f }, { "clip", 0.2f } } },
        { "Snare Crack",{ { "punch", 0.6f }, { "body", 0.4f }, { "sizzle", 0.4f }, { "sizzleMode", 1.0f }, { "heat", 0.25f },
                          { "heatMode", 1.0f }, { "midHz", 1200.0f }, { "midDb", 2.0f }, { "clipOn", 1.0f }, { "clip", 0.2f } } },
        { "Hats Air",   { { "punch", 0.3f }, { "sizzle", 0.45f }, { "filterOn", 1.0f }, { "hpHz", 300.0f },
                          { "widthOn", 1.0f }, { "width", 140.0f }, { "widthHz", 300.0f } } },
        { "Drum Bus",   { { "style", 1.0f }, { "magnitude", 0.8f }, { "punch", 0.3f }, { "boost", 0.25f }, { "boostHz", 60.0f },
                          { "heat", 0.2f }, { "heatMode", 1.0f }, { "sizzle", 0.25f }, { "widthOn", 1.0f }, { "width", 115.0f },
                          { "clipOn", 1.0f }, { "clip", 0.3f }, { "autoGain", 1.0f } } },
        { "Lo-Fi Drums",{ { "heat", 0.55f }, { "heatMode", 3.0f }, { "filterOn", 1.0f }, { "hpHz", 60.0f }, { "lpHz", 6000.0f },
                          { "tilt", -2.0f }, { "punch", 0.35f }, { "clipOn", 1.0f }, { "clip", 0.4f }, { "clipMode", 1.0f },
                          { "autoGain", 1.0f } } },
    };
    return list;
}

void BoomProcessor::setCurrentProgram (int index)
{
    const auto& list = presets();
    if (! isPositiveAndBelow (index, (int) list.size()))
        return;

    currentPreset = index;

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
            if (rp->getParameterID() != "bypass")
                rp->setValueNotifyingHost (rp->getDefaultValue());

    for (const auto& [id, value] : list[(size_t) index].values)
        if (auto* rp = params.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

const String BoomProcessor::getProgramName (int index)
{
    const auto& list = presets();
    return isPositiveAndBelow (index, (int) list.size()) ? String (list[(size_t) index].name) : String();
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new BoomProcessor(); }
