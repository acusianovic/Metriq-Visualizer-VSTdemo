#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::StringArray visualPresetChoices()
{
    return {
        "Organic Bloom",
        "Neural Ribbon",
        "Spectral Garden",
        "Pulse Sculpture",
        "Deep Orbit",
        "Minimal Trace",
        "Pitch / Timbre / Motion",
        "Rhythm / Brightness / Texture",
        "Audio PCA-ish",
        "Spectral Orbit"
    };
}
}

MetriqVisualizerPrototypeAudioProcessor::MetriqVisualizerPrototypeAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "MetriqVisualizerState", createParameterLayout())
{
}

MetriqVisualizerPrototypeAudioProcessor::APVTS::ParameterLayout MetriqVisualizerPrototypeAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterChoice>(ParameterIds::preset, "Visual Preset", visualPresetChoices(), 0));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(ParameterIds::normalizeMode, "Normalize Mode", juce::StringArray { "Z-Score", "Fixed", "Hybrid" }, 2));
    params.push_back(std::make_unique<juce::AudioParameterChoice>(ParameterIds::frameMode, "Frame Mode", juce::StringArray { "Axes", "Ghost Cube", "Compass", "Off" }, 1));

    params.push_back(std::make_unique<juce::AudioParameterInt>(ParameterIds::fftOrder, "FFT Size", LiveFeatureExtractor::minFftOrder, LiveFeatureExtractor::maxFftOrder, LiveFeatureExtractor::defaultFftOrder));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::zoom, "Zoom", juce::NormalisableRange<float>(0.7f, 2.2f, 0.01f), 1.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::orbitSpeed, "Orbit Speed", juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 0.45f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::curve, "Curve", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.62f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::glow, "Glow", juce::NormalisableRange<float>(0.1f, 10.0f, 0.01f), 0.75f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::decay, "Decay", juce::NormalisableRange<float>(0.1f, 8.0f, 0.01f), 1.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::motion, "Motion", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.58f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::life, "Life", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.62f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::bloom, "Bloom", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.36f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::depth, "Depth", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.55f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::reactivity, "Reactivity", juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.60f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::xMin, "X Min", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), -3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::xMax, "X Max", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), 3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::yMin, "Y Min", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), -3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::yMax, "Y Max", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), 3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::zMin, "Z Min", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), -3.0f));
    params.push_back(std::make_unique<juce::AudioParameterFloat>(ParameterIds::zMax, "Z Max", juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f), 3.0f));

    return { params.begin(), params.end() };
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
    if (auto state = parameters.copyState().createXml())
        copyXmlToBinary(*state, destData);
}

void MetriqVisualizerPrototypeAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto state = getXmlFromBinary(data, sizeInBytes))
    {
        if (state->hasTagName(parameters.state.getType()))
        {
            parameters.replaceState(juce::ValueTree::fromXml(*state));
            setAnalyzerFftOrder((int) std::lround(parameters.getRawParameterValue(ParameterIds::fftOrder)->load()));
        }
    }
}

void MetriqVisualizerPrototypeAudioProcessor::updateAnalyzer()
{
    analyzer.update();
}

LiveFeatureExtractor::Snapshot MetriqVisualizerPrototypeAudioProcessor::getAnalyzerSnapshot() const
{
    return analyzer.getSnapshot();
}

void MetriqVisualizerPrototypeAudioProcessor::setAnalyzerFftOrder(int fftOrder)
{
    analyzer.setFftOrder(fftOrder);
}

int MetriqVisualizerPrototypeAudioProcessor::getAnalyzerFftOrder() const
{
    return analyzer.getFftOrder();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MetriqVisualizerPrototypeAudioProcessor();
}
