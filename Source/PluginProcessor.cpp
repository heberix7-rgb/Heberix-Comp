#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
void History::attach (juce::AudioProcessor& proc)
{
    params = proc.getParameters();
    snapshot.resize ((size_t) params.size());
    for (auto* p : params) p->addListener (this);
}

History::~History()
{
    for (auto* p : params) p->removeListener (this);
}

void History::begin()
{
    if (applying || depth++ > 0) return;
    for (int i = 0; i < params.size(); ++i) snapshot[(size_t) i] = params[i]->getValue();
}

void History::end()
{
    if (applying || depth == 0 || --depth > 0) return;
    std::vector<Change> changes;
    for (int i = 0; i < params.size(); ++i)
        if (std::abs (params[i]->getValue() - snapshot[(size_t) i]) > 1.0e-6f)
            changes.push_back ({ i, snapshot[(size_t) i], params[i]->getValue() });
    if (changes.empty()) return;
    done.push_back (std::move (changes));
    if (done.size() > 100) done.erase (done.begin());
    undone.clear();
}

void History::parameterGestureChanged (int, bool starting)
{
    if (auto* mm = juce::MessageManager::getInstanceWithoutCreating())
        if (mm->isThisTheMessageThread())
            starting ? begin() : end();
}

void History::apply (const std::vector<Change>& changes, bool useBefore)
{
    applying = true;
    for (auto& c : changes)
    {
        auto* p = params[c.index];
        p->beginChangeGesture();
        p->setValueNotifyingHost (useBefore ? c.before : c.after);
        p->endChangeGesture();
    }
    applying = false;
}

bool History::undo()
{
    if (done.empty() || depth > 0) return false;
    apply (done.back(), true);
    undone.push_back (std::move (done.back()));
    done.pop_back();
    return true;
}

bool History::redo()
{
    if (undone.empty() || depth > 0) return false;
    apply (undone.back(), false);
    done.push_back (std::move (undone.back()));
    undone.pop_back();
    return true;
}

//==============================================================================
APVTS::ParameterLayout CompProcessor::createLayout()
{
    APVTS::ParameterLayout layout;

    auto number = [&layout] (const char* id, const char* name, juce::NormalisableRange<float> range,
                             float def, const char* unit, int decimals)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { id, 1 }, name, range, def,
            juce::AudioParameterFloatAttributes().withLabel (unit)
                .withStringFromValueFunction ([decimals] (float v, int) { return juce::String (v, decimals); })));
    };
    auto log = [] (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    };
    auto lin = [] (float lo, float hi) { return juce::NormalisableRange<float> (lo, hi, 0.01f); };

    number ("threshold", "Threshold",      lin (-60, 0),              -18.0f, "dB", 1);
    number ("ratio",     "Ratio",          log (1, 20, 4),              4.0f, ":1", 2);
    number ("attack",    "Attack",         log (0.1f, 100, 10),        10.0f, "ms", 1);
    number ("release",   "Release",        log (10, 2000, 160),       150.0f, "ms", 0);
    number ("output",    "Output Gain",    lin (-18, 18),               0.0f, "dB", 1);
    number ("mix",       "Mix",            lin (0, 100),              100.0f, "%",  0);
    number ("trim",      "Trim",           lin (-18, 18),               0.0f, "dB", 1);
    number ("knee",      "Knee",           lin (0, 24),                 6.0f, "dB", 1);
    number ("feel",      "Feel",           lin (-100, 100),             0.0f, "%",  0);
    number ("link",      "Stereo Link",    lin (0, 100),              100.0f, "%",  0);
    number ("schpf",     "Sidechain HPF",  log (20, 500, 100),         20.0f, "Hz", 0);
    number ("ceiling",   "Limiter Ceiling", lin (-12, 0),              -0.3f, "dB", 1);

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "mode", 1 }, "Character",
                    juce::StringArray { "Clean", "Smooth", "Electro", "Warm" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "autorelease", 1 }, "Auto Release", false));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "detector", 1 }, "Detector",
                    juce::StringArray { "Peak", "RMS" }, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "curve", 1 }, "Curve",
                    juce::StringArray { "Compress", "Upward Expand" }, 0));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "limiter", 1 }, "Limiter", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
    return layout;
}

CompProcessor::CompProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "HEBERIXCOMP", createLayout())
{
    for (int i = 0; i < ids::all.size(); ++i) raw[(size_t) i] = apvts.getRawParameterValue (ids::all[i]);
    apvts.state.setProperty ("presetName", "Plano", nullptr);
    history.attach (*this);
    otherSlot = captureValues();
}

bool CompProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet()
        && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

heberix::Params CompProcessor::readParams() const
{
    auto v = [this] (int i) { return (double) raw[(size_t) i]->load(); };
    heberix::Params p;
    p.thresholdDb = v (0); p.ratio = v (1); p.attackMs = v (2); p.releaseMs = v (3);
    p.makeupDb = v (4); p.mix = v (5) / 100.0; p.trimDb = v (6); p.kneeDb = v (7);
    p.feel = v (8) / 100.0; p.link = v (9) / 100.0; p.scHpfHz = v (10); p.ceilingDb = v (11);
    p.mode = (heberix::Mode) juce::roundToInt (v (12));
    p.autoRelease = v (13) > 0.5; p.rms = v (14) > 0.5; p.expand = v (15) > 0.5;
    p.limiter = v (16) > 0.5; p.bypass = v (17) > 0.5;
    return p;
}

void CompProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate);
    setLatencySamples (engine.latencySamples());
    meterIn = 0; meterOut = 0; meterReduction = 0; meterBoost = 0; meterLimiter = 0;
}

template <typename Sample>
void CompProcessor::run (juce::AudioBuffer<Sample>& buffer, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    auto p = readParams();
    p.bypass = p.bypass || forceBypass;
    engine.setParams (p);

    const auto m = engine.process (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), buffer.getNumSamples());

    storeMax (meterIn, (float) m.inPeak);
    storeMax (meterOut, (float) m.outPeak);
    storeMax (meterReduction, p.bypass ? 0.0f : (float) juce::jmax (0.0, -m.compGainDb));
    storeMax (meterBoost,     p.bypass ? 0.0f : (float) juce::jmax (0.0,  m.compGainDb));
    storeMax (meterLimiter,   p.bypass ? 0.0f : (float) m.limiterGrDb);
}

//==============================================================================
juce::ValueTree CompProcessor::captureValues() const
{
    juce::ValueTree t ("VALUES");
    for (auto& id : ids::all)
        if (id != "bypass")
            t.setProperty (id, apvts.getParameter (id)->getValue(), nullptr);
    t.setProperty ("presetName", presetName(), nullptr);
    return t;
}

void CompProcessor::applyValues (const juce::ValueTree& t)
{
    for (auto& id : ids::all)
        if (t.hasProperty (id))
        {
            auto* p = apvts.getParameter (id);
            const auto v = juce::jlimit (0.0f, 1.0f, (float) t.getProperty (id));
            p->beginChangeGesture();
            p->setValueNotifyingHost (v);
            p->endChangeGesture();
        }
    apvts.state.setProperty ("presetName", t.getProperty ("presetName", "Plano"), nullptr);
}

void CompProcessor::selectSlot (int newSlot)
{
    if (newSlot == slot) return;
    auto current = captureValues();
    history.begin();
    applyValues (otherSlot);
    history.end();
    otherSlot = current;
    slot = newSlot;
}

namespace
{
    struct Preset
    {
        const char* name;
        float thr, ratio, att, rel, out, mix, knee, hpf;
        int mode; bool autoRel, rms;
    };

    constexpr Preset presets[] =
    {
        { "Plano",             0,  1.0f, 10, 150, 0,   100,  6, 20, 0, false, false },
        { "Control Vocal",   -22,  3.0f, 10, 140, 3,   100,  8, 90, 1, true,  false },
        { "Voz al Frente",   -26,  4.5f,  4,  90, 5,   100,  6, 90, 3, false, false },
        { "Bajo Firme",      -20,  4.0f, 25, 180, 3,   100,  6, 20, 3, false, true  },
        { "Pegamento de Bus",-18,  2.0f, 30, 200, 1.5f,100, 10, 80, 1, true,  true  },
        { "Compresion Suave",-20,  1.6f, 20, 250, 1,   100, 18, 20, 1, true,  true  },
        { "Bateria Paralela",-32,  8.0f,  2,  80, 6,    45,  3, 60, 2, false, false },
        { "Master Ligero",   -14,  1.5f, 35, 300, 0.5f,100, 12, 60, 0, true,  true  },
    };
}

juce::StringArray CompProcessor::presetNames()
{
    juce::StringArray names;
    for (auto& p : presets) names.add (p.name);
    return names;
}

int CompProcessor::presetIndex() const { return presetNames().indexOf (presetName()); }

void CompProcessor::loadPreset (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) std::size (presets))) return;
    const auto& pr = presets[index];
    const std::pair<const char*, float> values[] =
    {
        { "threshold", pr.thr }, { "ratio", pr.ratio }, { "attack", pr.att }, { "release", pr.rel },
        { "output", pr.out }, { "mix", pr.mix }, { "trim", 0.0f }, { "knee", pr.knee }, { "feel", 0.0f },
        { "link", 100.0f }, { "schpf", pr.hpf }, { "ceiling", -0.3f }, { "mode", (float) pr.mode },
        { "autorelease", pr.autoRel ? 1.0f : 0.0f }, { "detector", pr.rms ? 1.0f : 0.0f }, { "curve", 0.0f },
        { "limiter", index == 0 ? 0.0f : 1.0f }
    };
    history.begin();
    for (auto& [id, value] : values)
    {
        auto* p = apvts.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
    history.end();
    apvts.state.setProperty ("presetName", juce::String (pr.name), nullptr);
}

bool CompProcessor::savePresetFile (const juce::File& file)
{
    apvts.state.setProperty ("presetName", file.getFileNameWithoutExtension(), nullptr);
    auto xml = captureValues().createXml();
    return xml != nullptr && xml->writeTo (file);
}

bool CompProcessor::loadPresetFile (const juce::File& file)
{
    auto xml = juce::parseXML (file);
    if (xml == nullptr || ! xml->hasTagName ("VALUES")) return false;
    history.begin();
    applyValues (juce::ValueTree::fromXml (*xml));
    history.end();
    return true;
}

void CompProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("HEBERIX_COMP_STATE");
    root.setProperty ("version", 1, nullptr);
    root.setProperty ("skin", skinIndex.load(), nullptr);
    root.setProperty ("uiScale", uiScale.load(), nullptr);
    root.setProperty ("slot", slot, nullptr);
    auto current = captureValues();
    current.setProperty ("bypass", apvts.getParameter ("bypass")->getValue(), nullptr);
    root.appendChild (current, nullptr);
    auto other = otherSlot.createCopy();
    juce::ValueTree wrapper ("OTHER");
    wrapper.appendChild (other, nullptr);
    root.appendChild (wrapper, nullptr);
    if (auto xml = root.createXml()) copyXmlToBinary (*xml, dest);
}

void CompProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName ("HEBERIX_COMP_STATE")) return;
    const auto root = juce::ValueTree::fromXml (*xml);
    setSkin (root.getProperty ("skin", 0));
    uiScale = juce::jlimit (0.5f, 1.25f, (float) root.getProperty ("uiScale", 0.65f));
    slot = juce::jlimit (0, 1, (int) root.getProperty ("slot", 0));

    const auto values = root.getChildWithName ("VALUES");
    for (auto& id : ids::all)
        if (values.hasProperty (id))
            apvts.getParameter (id)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (float) values.getProperty (id)));
    apvts.state.setProperty ("presetName", values.getProperty ("presetName", "Plano"), nullptr);

    const auto other = root.getChildWithName ("OTHER").getChild (0);
    if (other.isValid()) otherSlot = other.createCopy();
    history.clear();
}

juce::AudioProcessorEditor* CompProcessor::createEditor() { return new CompEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompProcessor(); }
