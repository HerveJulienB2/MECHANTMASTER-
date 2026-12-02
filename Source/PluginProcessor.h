#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "Parameters.h"
#include "Racks.h"
#include "Glue.h"
#include "Loudness.h"
#include "Space.h"
#include "Analog.h"

// Petit tampon circulaire sans verrou : le thread audio ecrit, l'interface lit.
struct ScopeRing
{
    static constexpr int size = 4096;
    float data[size] {};
    std::atomic<int> write { 0 };

    void push (float x) noexcept
    {
        const int w = write.load (std::memory_order_relaxed);
        data[w] = x;
        write.store ((w + 1) & (size - 1), std::memory_order_release);
    }
};

class MechantProcessor : public juce::AudioProcessor
{
public:
    MechantProcessor();
    ~MechantProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    using juce::AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Mechant Master"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Ordre des racks (indices Params::Rack), modifiable depuis l'interface.
    std::array<int, Params::numRacks> getOrder() const noexcept;
    void setOrder (const std::array<int, Params::numRacks>& order) noexcept;

    juce::AudioProcessorValueTreeState apvts;

    // Mesures pour l'interface
    std::atomic<float> inRms[2] {}, outRms[2] {}, inPeak[2] {}, outPeak[2] {};
    std::atomic<double> sampleRateForUi { 44100.0 };
    std::atomic<double> ppqForUi { 0.0 };
    std::atomic<double> bpmForUi { 120.0 };
    std::atomic<bool> sidechainConnected { false };
    ScopeRing scope, scopeL, scopeR;

    EqRack eqRack;
    CompRack compRack;
    DuckRack duckRack;
    DriveRack driveRack;
    GlitchRack glitchRack;
    GlueRack glueRack;
    SpaceRack spaceRack;
    LoudnessMeter loudness;
    AutoGain rackAg[Params::numRacks], globalAg;

private:
    static std::uint32_t pack (const std::array<int, Params::numRacks>& o) noexcept;
    static std::array<int, Params::numRacks> unpack (std::uint32_t v) noexcept;
    void measure (const juce::AudioBuffer<float>& b, int n, std::atomic<float>* rms, std::atomic<float>* peak);

    std::atomic<std::uint32_t> order;
    juce::AudioBuffer<float> dryScratch;
    juce::SmoothedValue<float> rackOn[Params::numRacks];
    P rackOnParam[Params::numRacks];
    P inGain, outGain, clipOn, ceiling, analogOn, analogModel, analogDrive, autoGainAmt;
    P rackAuto[Params::numRacks];
    juce::SmoothedValue<float> inSm;
    OutputStage outStage;
    double internalPpq = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MechantProcessor)
};
