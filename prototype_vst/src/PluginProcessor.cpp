#include "PluginProcessor.h"
#include "PluginEditor.h"

MetriqVisualizerPrototypeAudioProcessor::MetriqVisualizerPrototypeAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

void MetriqVisualizerPrototypeAudioProcessor::prepareToPlay(double sampleRate, int)
{
    analyzer.prepare(sampleRate);
}

void MetriqVisualizerPrototypeAudioProcessor::releaseResources()
{
    analyzer.clear();
}

bool MetriqVisualizerPrototypeAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainIn = layouts.getMainInputChannelSet();
    const auto mainOut = layouts.getMainOutputChannelSet();
    return ! mainIn.isDisabled() && mainIn == mainOut && (mainIn == juce::AudioChannelSet::mono() || mainIn == juce::AudioChannelSet::stereo());
}

void MetriqVisualizerPrototypeAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    analyzer.pushAudioBlock(buffer);
}

juce::AudioProcessorEditor* MetriqVisualizerPrototypeAudioProcessor::createEditor()
{
    return new MetriqVisualizerPrototypeAudioProcessorEditor(*this);
}

bool MetriqVisualizerPrototypeAudioProcessor::hasEditor() const
{
    return true;
}

const juce::String MetriqVisualizerPrototypeAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool MetriqVisualizerPrototypeAudioProcessor::acceptsMidi() const
{
    return false;
}

bool MetriqVisualizerPrototypeAudioProcessor::producesMidi() const
{
    return false;
}

bool MetriqVisualizerPrototypeAudioProcessor::isMidiEffect() const
{
    return false;
}

double MetriqVisualizerPrototypeAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int MetriqVisualizerPrototypeAudioProcessor::getNumPrograms()
{
    return 1;
}

int MetriqVisualizerPrototypeAudioProcessor::getCurrentProgram()
{
    return 0;
}

void MetriqVisualizerPrototypeAudioProcessor::setCurrentProgram(int)
{
}

const juce::String MetriqVisualizerPrototypeAudioProcessor::getProgramName(int)
{
    return {};
}

void MetriqVisualizerPrototypeAudioProcessor::changeProgramName(int, const juce::String&)
{
}

void MetriqVisualizerPrototypeAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream stream(destData, false);
    stream.writeInt(1);
}

void MetriqVisualizerPrototypeAudioProcessor::setStateInformation(const void*, int)
{
}

void MetriqVisualizerPrototypeAudioProcessor::updateAnalyzer()
{
    analyzer.update();
}

LiveFeatureExtractor::Snapshot MetriqVisualizerPrototypeAudioProcessor::getAnalyzerSnapshot() const
{
    return analyzer.getSnapshot();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MetriqVisualizerPrototypeAudioProcessor();
}
