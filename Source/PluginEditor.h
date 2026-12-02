#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

// Interface provisoire (en attente du choix de la direction visuelle).
class MechantEditor : public juce::GenericAudioProcessorEditor
{
public:
    explicit MechantEditor (MechantProcessor& p) : juce::GenericAudioProcessorEditor (p) { setSize (600, 700); }
};
