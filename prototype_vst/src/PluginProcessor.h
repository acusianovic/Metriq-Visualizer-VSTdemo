#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "LiveFeatureExtractor.h"

class MetriqVisualizerPrototypeAudioProcessor final : public juce::AudioProcessor
{
public:
    using APVTS = juce::AudioProcessorValueTreeState;

    struct ParameterIds
    {
        static inline const juce::String preset { "visualPreset" };
        static inline const juce::String normalizeMode { "normalizeMode" };
        static inline const juce::String frameMode { "frameMode" };
        static inline const juce::String fftOrder { "fftOrder" };
        static inline const juce::String zoom { "zoom" };
        static inline const juce::String orbitSpeed { "orbitSpeed" };
        static inline const juce::String curve { "curve" };
        static inline const juce::String glow { "glow" };
        static inline const juce::String decay { "decay" };
        static inline const juce::String motion { "motion" };
        static inline const juce::String life { "life" };
        static inline const juce::String bloom { "bloom" };
        static inline const juce::String depth { "depth" };
        static inline const juce::String reactivity { "reactivity" };
        static inline const juce::String xMin { "xMin" };
        static inline const juce::String xMax { "xMax" };
        static inline const juce::String yMin { "yMin" };
        static inline const juce::String yMax { "yMax" };
        static inline const juce::String zMin { "zMin" };
        static inline const juce::String zMax { "zMax" };
    };

    MetriqVisualizerPrototypeAudioProcessor();
    ~MetriqVisualizerPrototypeAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    void updateAnalyzer();
    LiveFeatureExtractor::Snapshot getAnalyzerSnapshot() const;
    void setAnalyzerFftOrder(int fftOrder);
    int getAnalyzerFftOrder() const;
    APVTS& getState() noexcept { return parameters; }
    const APVTS& getState() const noexcept { return parameters; }

private:
    static APVTS::ParameterLayout createParameterLayout();

    LiveFeatureExtractor analyzer;
    APVTS parameters;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MetriqVisualizerPrototypeAudioProcessor)
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
