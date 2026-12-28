#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

struct Skin
{
    const char* name;
    juce::Colour bg, panel, well, edge, accent, text, dim, onAccent, warn;
};

const Skin& skinAt (int index);

class CompView;

class CompEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int baseW = 1536, baseH = 1200;

    explicit CompEditor (CompProcessor&);
    ~CompEditor() override;
    void resized() override;

private:
    CompProcessor& processor;
    std::unique_ptr<CompView> view;
};
