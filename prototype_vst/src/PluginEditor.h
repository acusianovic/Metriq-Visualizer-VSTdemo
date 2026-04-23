#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

class VisualizerPanel final : public juce::Component
{
public:
    enum class NormalizeMode
    {
        zscore = 0,
        fixed = 1,
        hybrid = 2,
    };

    void setSnapshot(
        const LiveFeatureExtractor::Snapshot& nextSnapshot,
        int nextPresetIndex,
        float nextZoom,
        float nextOrbitAngle,
        NormalizeMode nextNormalizeMode,
        float nextTraceGlowSize,
        float nextTraceDecayLength,
        float nextAxisMinX,
        float nextAxisMaxX,
        float nextAxisMinY,
        float nextAxisMaxY,
        float nextAxisMinZ,
        float nextAxisMaxZ);
    void paint(juce::Graphics& g) override;

private:
    void drawScene(juce::Graphics& g, juce::Rectangle<float> bounds) const;

    LiveFeatureExtractor::Snapshot snapshot;
    int presetIndex = 0;
    float zoom = 1.0f;
    float orbitAngle = juce::MathConstants<float>::pi;
    NormalizeMode normalizeMode = NormalizeMode::zscore;
    float traceGlowSize = 1.0f;
    float traceDecayLength = 1.0f;
    float axisMinX = -3.0f;
    float axisMaxX = 3.0f;
    float axisMinY = -3.0f;
    float axisMaxY = 3.0f;
    float axisMinZ = -3.0f;
    float axisMaxZ = 3.0f;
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
    juce::Label presetLabel;
    juce::Label normalizeLabel;
    juce::Label zoomLabel;
    juce::Label speedLabel;
    juce::Label glowLabel;
    juce::Label decayLabel;
    juce::Label xMinLabel;
    juce::Label xMaxLabel;
    juce::Label yMinLabel;
    juce::Label yMaxLabel;
    juce::Label zMinLabel;
    juce::Label zMaxLabel;
    juce::ComboBox presetSelector;
    juce::ComboBox normalizeSelector;
    juce::Slider zoomSlider;
    juce::Slider orbitSpeedSlider;
    juce::Slider traceGlowSlider;
    juce::Slider traceDecaySlider;
    juce::Slider xMinSlider;
    juce::Slider xMaxSlider;
    juce::Slider yMinSlider;
    juce::Slider yMaxSlider;
    juce::Slider zMinSlider;
    juce::Slider zMaxSlider;
    float orbitAngle = juce::MathConstants<float>::pi;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MetriqVisualizerPrototypeAudioProcessorEditor)
};
