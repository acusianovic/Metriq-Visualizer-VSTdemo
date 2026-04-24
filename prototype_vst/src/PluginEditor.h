#pragma once

#include <array>
#include <cstdint>

#include <juce_gui_extra/juce_gui_extra.h>

#include "PluginProcessor.h"

class VisualizerPanel final : public juce::Component
{
public:
    struct AxisBounds
    {
        float xMin = -3.0f;
        float xMax = 3.0f;
        float yMin = -3.0f;
        float yMax = 3.0f;
        float zMin = -3.0f;
        float zMax = 3.0f;
        bool valid = false;
    };

    enum class NormalizeMode
    {
        zscore = 0,
        fixed = 1,
        hybrid = 2,
    };

    enum class FrameMode
    {
        axes = 0,
        ghost = 1,
        compass = 2,
        off = 3,
    };

    void setSnapshot(
        const LiveFeatureExtractor::Snapshot& nextSnapshot,
        int nextPresetIndex,
        float nextZoom,
        float nextOrbitAngle,
        NormalizeMode nextNormalizeMode,
        FrameMode nextFrameMode,
        float nextCurveAmount,
        float nextTraceGlowSize,
        float nextTraceDecayLength,
        float nextMotionAmount,
        float nextLifeAmount,
        float nextBloomAmount,
        float nextDepthAmount,
        float nextReactivityAmount,
        float nextAxisMinX,
        float nextAxisMaxX,
        float nextAxisMinY,
        float nextAxisMaxY,
        float nextAxisMinZ,
        float nextAxisMaxZ);
    void paint(juce::Graphics& g) override;
    AxisBounds getObservedAxisBounds() const noexcept { return observedAxisBounds; }
    void forgetObservedAxisBounds() noexcept { observedAxisBounds = {}; }

private:
    void drawScene(juce::Graphics& g, juce::Rectangle<float> bounds) const;
    void updateObservedAxisBounds(const std::vector<float>& xValues, const std::vector<float>& yValues, const std::vector<float>& zValues) const;
    void resetTrailVisualCache() const noexcept;

    LiveFeatureExtractor::Snapshot snapshot;
    int presetIndex = 0;
    float zoom = 1.0f;
    float orbitAngle = juce::MathConstants<float>::pi;
    NormalizeMode normalizeMode = NormalizeMode::zscore;
    FrameMode frameMode = FrameMode::ghost;
    float curveAmount = 0.5f;
    float traceGlowSize = 1.0f;
    float traceDecayLength = 1.0f;
    float motionAmount = 0.5f;
    float lifeAmount = 0.5f;
    float bloomAmount = 0.5f;
    float depthAmount = 0.5f;
    float reactivityAmount = 0.5f;
    float axisMinX = -3.0f;
    float axisMaxX = 3.0f;
    float axisMinY = -3.0f;
    float axisMaxY = 3.0f;
    float axisMinZ = -3.0f;
    float axisMaxZ = 3.0f;
    mutable AxisBounds observedAxisBounds;
    mutable std::array<uint64_t, LiveFeatureExtractor::historyPoints> cachedTrailFrameIds {};
    mutable std::array<float, LiveFeatureExtractor::historyPoints> cachedTrailHueNorms {};
    mutable std::array<float, LiveFeatureExtractor::historyPoints> cachedTrailSaturationNorms {};
    mutable std::array<float, LiveFeatureExtractor::historyPoints> cachedTrailBrightnessNorms {};
    mutable std::array<float, LiveFeatureExtractor::historyPoints> cachedTrailSizeNorms {};
    mutable std::array<float, LiveFeatureExtractor::historyPoints> cachedTrailIntensityNorms {};
    mutable uint64_t lastSnapshotFrameId = 0;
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
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    void timerCallback() override;
    void updateAdvancedVisibility();
    void updateDynamicTooltips();
    float parameterValue(const juce::String& parameterId) const;
    void setParameterValue(const juce::String& parameterId, float value);
    void autoscaleAxesToObservedBounds();
    void forgetObservedAxisBounds();

    MetriqVisualizerPrototypeAudioProcessor& pluginProcessor;
    juce::TooltipWindow tooltipWindow;
    VisualizerPanel visualizer;
    juce::Label presetLabel;
    juce::Label normalizeLabel;
    juce::Label frameLabel;
    juce::Label zoomLabel;
    juce::Label speedLabel;
    juce::Label fftLabel;
    juce::Label curveLabel;
    juce::Label glowLabel;
    juce::Label decayLabel;
    juce::Label motionLabel;
    juce::Label lifeLabel;
    juce::Label bloomLabel;
    juce::Label depthLabel;
    juce::Label reactivityLabel;
    juce::Label xMinLabel;
    juce::Label xMaxLabel;
    juce::Label yMinLabel;
    juce::Label yMaxLabel;
    juce::Label zMinLabel;
    juce::Label zMaxLabel;
    juce::ComboBox presetSelector;
    juce::ComboBox normalizeSelector;
    juce::ComboBox frameSelector;
    juce::ToggleButton advancedToggle;
    juce::TextButton autoscaleButton;
    juce::TextButton forgetBoundsButton;
    juce::Slider fftSizeSlider;
    juce::Slider zoomSlider;
    juce::Slider orbitSpeedSlider;
    juce::Slider curveSlider;
    juce::Slider traceGlowSlider;
    juce::Slider traceDecaySlider;
    juce::Slider motionSlider;
    juce::Slider lifeSlider;
    juce::Slider bloomSlider;
    juce::Slider depthSlider;
    juce::Slider reactivitySlider;
    juce::Slider xMinSlider;
    juce::Slider xMaxSlider;
    juce::Slider yMinSlider;
    juce::Slider yMaxSlider;
    juce::Slider zMinSlider;
    juce::Slider zMaxSlider;

    std::unique_ptr<ComboBoxAttachment> presetAttachment;
    std::unique_ptr<ComboBoxAttachment> normalizeAttachment;
    std::unique_ptr<ComboBoxAttachment> frameAttachment;
    std::unique_ptr<SliderAttachment> fftAttachment;
    std::unique_ptr<SliderAttachment> zoomAttachment;
    std::unique_ptr<SliderAttachment> orbitSpeedAttachment;
    std::unique_ptr<SliderAttachment> curveAttachment;
    std::unique_ptr<SliderAttachment> glowAttachment;
    std::unique_ptr<SliderAttachment> decayAttachment;
    std::unique_ptr<SliderAttachment> motionAttachment;
    std::unique_ptr<SliderAttachment> lifeAttachment;
    std::unique_ptr<SliderAttachment> bloomAttachment;
    std::unique_ptr<SliderAttachment> depthAttachment;
    std::unique_ptr<SliderAttachment> reactivityAttachment;
    std::unique_ptr<SliderAttachment> xMinAttachment;
    std::unique_ptr<SliderAttachment> xMaxAttachment;
    std::unique_ptr<SliderAttachment> yMinAttachment;
    std::unique_ptr<SliderAttachment> yMaxAttachment;
    std::unique_ptr<SliderAttachment> zMinAttachment;
    std::unique_ptr<SliderAttachment> zMaxAttachment;

    float orbitAngle = juce::MathConstants<float>::pi;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MetriqVisualizerPrototypeAudioProcessorEditor)
};
