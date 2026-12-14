#pragma once

#include "MixPromptBuilder.h"
#include "VocalAnalyzer.h"
#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace voxcraft::ai
{

class LocalMixEngine
{
public:
    static AIMixResult process(const juce::String& request,
                               const VocalProfile& profile,
                               const juce::AudioProcessorValueTreeState& apvts);
};

} // namespace voxcraft::ai
