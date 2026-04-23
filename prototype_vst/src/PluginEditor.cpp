#include "PluginEditor.h"

namespace
{
const auto background = juce::Colour::fromRGB(7, 12, 18);
const auto panel = juce::Colour::fromRGB(14, 23, 34);
const auto outline = juce::Colour::fromRGB(34, 56, 75);
const auto accent = juce::Colour::fromRGB(52, 209, 173);
const auto accentSoft = juce::Colour::fromRGBA(52, 209, 173, 90);
const auto text = juce::Colour::fromRGB(232, 240, 247);
const auto muted = juce::Colour::fromRGB(153, 170, 189);
const auto warning = juce::Colour::fromRGB(255, 208, 124);

juce::String hzToString(float hz)
{
    if (hz <= 0.0f)
        return "--";
    if (hz >= 1000.0f)
        return juce::String(hz / 1000.0f, 2) + " kHz";
    return juce::String(hz, 1) + " Hz";
}
}

void VisualizerPanel::setSnapshot(LiveFeatureExtractor::Snapshot nextSnapshot)
{
    snapshot = nextSnapshot;
    repaint();
}

void VisualizerPanel::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(panel);
    g.fillRoundedRectangle(bounds, 18.0f);
    g.setColour(outline);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 18.0f, 1.0f);

    auto content = bounds.reduced(20.0f);
    auto header = content.removeFromTop(48.0f);
    auto footer = content.removeFromBottom(72.0f);
    auto topChart = content.removeFromTop(content.getHeight() * 0.58f);
    auto lowerChart = content.reduced(0.0f, 8.0f);

    g.setColour(text);
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText("Live Input Visualizer", header.removeFromTop(24.0f), juce::Justification::left);
    g.setColour(muted);
    g.setFont(juce::FontOptions(13.0f));
    g.drawText(snapshot.hasSignal ? "Listening to host audio input" : "Waiting for incoming signal", header, juce::Justification::left);

    drawWaveform(g, topChart);
    drawEnergyTrail(g, lowerChart);

    auto cardWidth = footer.getWidth() / 3.0f;
    drawMetricCard(g, footer.removeFromLeft(cardWidth).reduced(0.0f, 6.0f), "RMS", juce::String(snapshot.rms, 3));
    drawMetricCard(g, footer.removeFromLeft(cardWidth).reduced(6.0f, 6.0f), "Centroid", hzToString(snapshot.centroidHz));
    drawMetricCard(g, footer.reduced(6.0f, 6.0f), "Dominant", hzToString(snapshot.dominantHz));
}

void VisualizerPanel::drawWaveform(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    g.setColour(juce::Colours::black.withAlpha(0.12f));
    g.fillRoundedRectangle(bounds, 14.0f);
    g.setColour(outline.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds, 14.0f, 1.0f);

    auto centerY = bounds.getCentreY();
    g.setColour(muted.withAlpha(0.35f));
    g.drawLine(bounds.getX(), centerY, bounds.getRight(), centerY, 1.0f);

    juce::Path path;
    for (int i = 0; i < LiveFeatureExtractor::waveformPoints; ++i)
    {
        const auto x = juce::jmap((float) i, 0.0f, (float) (LiveFeatureExtractor::waveformPoints - 1), bounds.getX() + 8.0f, bounds.getRight() - 8.0f);
        const auto y = centerY - snapshot.waveform[(size_t) i] * (bounds.getHeight() * 0.42f);
        if (i == 0)
            path.startNewSubPath(x, y);
        else
            path.lineTo(x, y);
    }

    g.setColour(accentSoft);
    g.strokePath(path, juce::PathStrokeType(5.0f));
    g.setColour(accent);
    g.strokePath(path, juce::PathStrokeType(1.75f));
}

void VisualizerPanel::drawEnergyTrail(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    g.setColour(juce::Colours::black.withAlpha(0.12f));
    g.fillRoundedRectangle(bounds, 14.0f);
    g.setColour(outline.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds, 14.0f, 1.0f);

    auto inner = bounds.reduced(10.0f, 12.0f);
    const auto width = inner.getWidth() / (float) LiveFeatureExtractor::energyPoints;

    for (int i = 0; i < LiveFeatureExtractor::energyPoints; ++i)
    {
        const auto value = snapshot.energyTrail[(size_t) i];
        const auto x = inner.getX() + width * (float) i;
        const auto h = inner.getHeight() * juce::jlimit(0.02f, 1.0f, value);
        auto bar = juce::Rectangle<float>(x, inner.getBottom() - h, juce::jmax(1.0f, width - 1.5f), h);
        const auto colour = juce::Colour::fromHSV(0.42f - 0.18f * value, 0.72f, 0.92f, 0.88f);
        g.setColour(colour);
        g.fillRoundedRectangle(bar, 2.0f);
    }
}

void VisualizerPanel::drawMetricCard(juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& label, const juce::String& value) const
{
    g.setColour(juce::Colours::black.withAlpha(0.16f));
    g.fillRoundedRectangle(bounds, 12.0f);
    g.setColour(outline.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds, 12.0f, 1.0f);

    auto textBounds = bounds.reduced(14.0f, 10.0f);
    g.setColour(muted);
    g.setFont(juce::FontOptions(12.5f));
    g.drawText(label, textBounds.removeFromTop(18.0f), juce::Justification::left);
    g.setColour(value == "--" ? warning : text);
    g.setFont(juce::FontOptions(18.0f, juce::Font::bold));
    g.drawText(value, textBounds, juce::Justification::left);
}

MetriqVisualizerPrototypeAudioProcessorEditor::MetriqVisualizerPrototypeAudioProcessorEditor(MetriqVisualizerPrototypeAudioProcessor& p)
    : AudioProcessorEditor(&p), pluginProcessor(p)
{
    setSize(820, 560);

    titleLabel.setText("Metriq Visualizer Prototype", juce::dontSendNotification);
    titleLabel.setColour(juce::Label::textColourId, text);
    titleLabel.setFont(juce::FontOptions(28.0f, juce::Font::bold));
    addAndMakeVisible(titleLabel);

    subtitleLabel.setText("Realtime Ableton-facing proof of concept: host input in, visuals out.", juce::dontSendNotification);
    subtitleLabel.setColour(juce::Label::textColourId, muted);
    subtitleLabel.setFont(juce::FontOptions(15.0f));
    addAndMakeVisible(subtitleLabel);

    addAndMakeVisible(visualizer);
    startTimerHz(30);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);

    juce::ColourGradient glow(accent.withAlpha(0.15f), 90.0f, 40.0f, juce::Colours::transparentBlack, 520.0f, 340.0f, true);
    g.setGradientFill(glow);
    g.fillEllipse(30.0f, 20.0f, 460.0f, 260.0f);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(24);
    titleLabel.setBounds(bounds.removeFromTop(34));
    subtitleLabel.setBounds(bounds.removeFromTop(24));
    bounds.removeFromTop(18);
    visualizer.setBounds(bounds);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::timerCallback()
{
    pluginProcessor.updateAnalyzer();
    visualizer.setSnapshot(pluginProcessor.getAnalyzerSnapshot());
}
