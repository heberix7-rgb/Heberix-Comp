#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Engine.h"

namespace ids
{
    inline const juce::StringArray all { "threshold", "ratio", "attack", "release", "output", "mix", "trim",
                                         "knee", "feel", "link", "schpf", "ceiling", "mode", "autorelease",
                                         "detector", "curve", "limiter", "bypass" };
}

// Historial basado en gestos del usuario: la automatización del host no crea entradas.
class History : private juce::AudioProcessorParameter::Listener
{
public:
    void attach (juce::AudioProcessor& proc);
    ~History() override;
    void begin();
    void end();
    bool undo();
    bool redo();
    void clear() { done.clear(); undone.clear(); depth = 0; }
    bool canUndo() const { return ! done.empty(); }
    bool canRedo() const { return ! undone.empty(); }

private:
    struct Change { int index; float before, after; };
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override;
    void apply (const std::vector<Change>&, bool useBefore);

    juce::Array<juce::AudioProcessorParameter*> params;
    std::vector<float> snapshot;
    std::vector<std::vector<Change>> done, undone;
    int depth = 0;
    bool applying = false;
};

class CompProcessor : public juce::AudioProcessor
{
public:
    CompProcessor();

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    bool supportsDoublePrecisionProcessing() const override { return true; }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override  { run (b, false); }
    void processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override { run (b, false); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override  { run (b, true); }
    void processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer&) override { run (b, true); }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "HEBERIX COMP"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Hilo de mensajes
    static juce::StringArray presetNames();
    void loadPreset (int index);
    int presetIndex() const;
    juce::String presetName() const { return apvts.state.getProperty ("presetName", "Plano").toString(); }
    void selectSlot (int slot);
    int currentSlot() const { return slot; }
    bool savePresetFile (const juce::File&);
    bool loadPresetFile (const juce::File&);
    int skin() const { return skinIndex.load(); }
    void setSkin (int s) { skinIndex = juce::jlimit (0, 2, s); }

    static void storeMax (std::atomic<float>& a, float v)
    {
        auto old = a.load (std::memory_order_relaxed);
        while (v > old && ! a.compare_exchange_weak (old, v, std::memory_order_relaxed)) {}
    }

    juce::AudioProcessorValueTreeState apvts;
    History history;
    std::atomic<float> meterIn { 0 }, meterOut { 0 }, meterReduction { 0 }, meterBoost { 0 }, meterLimiter { 0 };
    std::atomic<float> uiScale { 0.65f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    template <typename Sample> void run (juce::AudioBuffer<Sample>&, bool forceBypass);
    heberix::Params readParams() const;
    juce::ValueTree captureValues() const;
    void applyValues (const juce::ValueTree&);

    heberix::Engine engine;
    std::array<std::atomic<float>*, 18> raw {};
    std::atomic<int> skinIndex { 0 };
    int slot = 0;
    juce::ValueTree otherSlot;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompProcessor)
};
