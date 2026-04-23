#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

class VisualizerPanel final : public juce::Component
{
public:
    void setSnapshot(LiveFeatureExtractor::Snapshot nextSnapshot);
    void paint(juce::Graphics& g) override;

private:
    void drawWaveform(juce::Graphics& g, juce::Rectangle<float> bounds) const;
    void drawEnergyTrail(juce::Graphics& g, juce::Rectangle<float> bounds) const;
    void drawMetricCard(juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& label, const juce::String& value) const;

    LiveFeatureExtractor::Snapshot snapshot;
};

class MetriqVisualizerPrototypeAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                                            private juce::Timer
{
public:
    explicit MetriqVisualizerPrototypeAudioProcessorEditor(MetriqVisualizerPrototypeAudioProcessor&);
    ~MetriqVisualizerPrototypeAudioProcessorEditor() override = default;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override;

    MetriqVisualizerPrototypeAudioProcessor& pluginProcessor;
    VisualizerPanel visualizer;
    juce::Label titleLabel;
    juce::Label subtitleLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MetriqVisualizerPrototypeAudioProcessorEditor)
};
