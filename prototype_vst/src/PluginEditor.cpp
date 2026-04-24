#include "PluginEditor.h"

namespace
{
const auto background = juce::Colour::fromRGB(7, 12, 18);
const auto panel = juce::Colour::fromRGB(14, 23, 34);
const auto panelAlt = juce::Colour::fromRGB(12, 19, 28);
const auto outline = juce::Colour::fromRGB(34, 56, 75);
const auto accent = juce::Colour::fromRGB(52, 209, 173);
const auto accentSoft = juce::Colour::fromRGBA(52, 209, 173, 90);
const auto text = juce::Colour::fromRGB(232, 240, 247);
const auto muted = juce::Colour::fromRGB(153, 170, 189);
const auto warning = juce::Colour::fromRGB(255, 208, 124);
constexpr int defaultEditorWidth = 920;
constexpr int defaultEditorHeight = 860;
constexpr int minEditorWidth = 700;
constexpr int minEditorHeight = 620;
constexpr int maxEditorWidth = 1280;
constexpr int maxEditorHeight = 1200;
constexpr int maxRenderedTrailPoints = 260;
constexpr int minRenderedTrailPoints = 96;

struct VisualPreset
{
    const char* name;
    const char* xLabel;
    const char* yLabel;
    const char* zLabel;
    const char* colorLabel;
    const char* sizeLabel;
    float axisMin = -1.0f;
    float axisMax = 1.0f;
};

constexpr std::array<VisualPreset, 10> presets {{
    { "Organic Bloom", "Tonal root", "Air / bloom", "Transient lift", "Loudness", "Envelope", -3.0f, 3.0f },
    { "Neural Ribbon", "Spectral motion", "Timbre bend", "Texture density", "Pitch", "Flux", -3.0f, 3.0f },
    { "Spectral Garden", "Low / high balance", "Tonal stability", "Brightness", "Chroma", "Presence", -3.0f, 3.0f },
    { "Pulse Sculpture", "Attack", "Envelope", "Bandwidth", "Dominant Hz", "Transient", -3.0f, 3.0f },
    { "Deep Orbit", "Pitch orbit", "Contrast", "Depth energy", "Spectral loudness", "Mass", -3.0f, 3.0f },
    { "Minimal Trace", "Pitch", "Loudness", "Motion", "Brightness", "Signal", -3.0f, 3.0f },
    { "Pitch / Timbre / Motion", "Pitch class", "Timbre", "Motion", "Spectral loudness", "Loudness", -3.0f, 3.0f },
    { "Rhythm / Brightness / Texture", "Rhythm", "Brightness", "Texture", "Dominant Hz", "Energy / noise", -3.0f, 3.0f },
    { "Audio PCA-ish", "MFCC 1", "MFCC 2", "Entropy", "Pitch", "Attack", -3.0f, 3.0f },
    { "Spectral Orbit", "Pitch", "Contrast", "Bandwidth", "Flux", "Presence", -3.0f, 3.0f },
}};

constexpr std::array<const char*, 10> presetDescriptions {{
    "Tonal center, air, transient lift, loudness color, and RMS/loudness-sized nodes. A breathing organic preset for melodic material and full mixes.",
    "Spectral motion, MFCC timbre bend, texture density, pitch color, and flux-sized nodes. Good for evolving synths, vocals, and sound design.",
    "Low/high balance, tonal stability, brightness, chroma color, and presence sizing. Good for harmonic stability and spectral balance.",
    "Attack, envelope, and bandwidth sculpture with dominant-frequency color and transient sizing. Built for drums, percussion, and rhythmic edits.",
    "Pitch orbit, spectral contrast, and depth energy with spectral-loudness color and mass sizing. Slow, spacious, and good for bass or drones.",
    "A restrained pitch/loudness/motion trace with brightness color and signal-level sizing. Useful for readable analytic viewing.",
    "Legacy pitch-class, timbre, and motion mapping with spectral-loudness color and loudness sizing.",
    "Legacy rhythm, brightness, and texture mapping with dominant-frequency color and energy/noise sizing.",
    "Legacy perceptual projection using MFCC axes and entropy with pitch color and attack sizing.",
    "Legacy pitch, contrast, and bandwidth orbit with flux color and presence sizing.",
}};

juce::String presetTooltipText(int presetIndex)
{
    presetIndex = juce::jlimit(0, (int) presets.size() - 1, presetIndex);
    const auto& preset = presets[(size_t) presetIndex];
    return juce::String(preset.name) + "\n"
        + presetDescriptions[(size_t) presetIndex] + "\n"
        + "Axes: " + juce::String(preset.xLabel) + " X / " + juce::String(preset.yLabel) + " Y / " + juce::String(preset.zLabel) + " Z\n"
        + "Color: " + preset.colorLabel + " | Size: " + preset.sizeLabel;
}

template <size_t N>
std::array<float, N> normalize01(const std::array<float, N>& input, int validCount)
{
    std::array<float, N> out {};
    if (validCount <= 0)
        return out;

    auto low = input[0];
    auto high = input[0];
    for (int i = 1; i < validCount; ++i)
    {
        low = std::min(low, input[(size_t) i]);
        high = std::max(high, input[(size_t) i]);
    }

    const auto span = high - low;
    if (std::abs(span) < 1.0e-6f)
    {
        for (int i = 0; i < validCount; ++i)
            out[(size_t) i] = 0.5f;
        return out;
    }

    for (int i = 0; i < validCount; ++i)
        out[(size_t) i] = juce::jlimit(0.0f, 1.0f, (input[(size_t) i] - low) / span);
    return out;
}

template <size_t N>
std::array<float, N> movingAverageHistory(const std::array<float, N>& input, int validCount, int window)
{
    std::array<float, N> out {};
    if (validCount <= 0)
        return out;

    const auto win = juce::jmax(1, window);
    if (win <= 1)
    {
        for (int i = 0; i < validCount; ++i)
            out[(size_t) i] = input[(size_t) i];
        return out;
    }

    const auto radius = win / 2;
    for (int i = 0; i < validCount; ++i)
    {
        const auto start = juce::jmax(0, i - radius);
        const auto end = juce::jmin(validCount - 1, i + radius);
        float sum = 0.0f;
        for (int j = start; j <= end; ++j)
            sum += input[(size_t) j];
        out[(size_t) i] = sum / (float) (end - start + 1);
    }
    return out;
}

template <size_t N>
std::array<float, N> zscoreHistory(const std::array<float, N>& input, int validCount)
{
    std::array<float, N> normalized {};
    if (validCount <= 0)
        return normalized;

    double mean = 0.0;
    for (int i = 0; i < validCount; ++i)
        mean += input[(size_t) i];
    mean /= (double) validCount;

    double variance = 0.0;
    for (int i = 0; i < validCount; ++i)
    {
        const auto delta = (double) input[(size_t) i] - mean;
        variance += delta * delta;
    }

    const auto stddev = std::sqrt(variance / (double) validCount);
    if (stddev < 1.0e-6)
        return normalized;

    for (int i = 0; i < validCount; ++i)
        normalized[(size_t) i] = (float) (((double) input[(size_t) i] - mean) / stddev);
    return normalized;
}

template <size_t N>
std::array<float, N> clipToRange(const std::array<float, N>& input, int validCount, float low, float high)
{
    std::array<float, N> out {};
    if (validCount <= 0)
        return out;

    for (int i = 0; i < validCount; ++i)
        out[(size_t) i] = juce::jlimit(low, high, input[(size_t) i]);
    return out;
}

template <size_t N>
std::array<float, N> mapLinearRange(const std::array<float, N>& input, int validCount, float inLow, float inHigh, float outLow, float outHigh)
{
    std::array<float, N> out {};
    if (validCount <= 0)
        return out;

    const auto inSpan = std::max(inHigh - inLow, 1.0e-6f);
    const auto outSpan = outHigh - outLow;
    for (int i = 0; i < validCount; ++i)
    {
        const auto normalized = juce::jlimit(0.0f, 1.0f, (input[(size_t) i] - inLow) / inSpan);
        out[(size_t) i] = outLow + normalized * outSpan;
    }
    return out;
}

template <size_t N>
std::array<float, N> mapLogHzRange(const std::array<float, N>& input, int validCount, float inLow, float inHigh, float outLow, float outHigh)
{
    std::array<float, N> out {};
    if (validCount <= 0)
        return out;

    const auto safeLow = std::max(inLow, 1.0f);
    const auto safeHigh = std::max(inHigh, safeLow + 1.0f);
    const auto lowLog = std::log(safeLow);
    const auto highLog = std::log(safeHigh);
    const auto logSpan = std::max(highLog - lowLog, 1.0e-6f);
    const auto outSpan = outHigh - outLow;

    for (int i = 0; i < validCount; ++i)
    {
        const auto clamped = std::max(input[(size_t) i], safeLow);
        const auto normalized = juce::jlimit(0.0f, 1.0f, (std::log(clamped) - lowLog) / logSpan);
        out[(size_t) i] = outLow + normalized * outSpan;
    }
    return out;
}

template <size_t N>
std::array<float, N> mapLog1pRange(const std::array<float, N>& input, int validCount, float inHigh, float outLow, float outHigh)
{
    std::array<float, N> out {};
    if (validCount <= 0)
        return out;

    const auto highLog = std::log1p(std::max(inHigh, 1.0e-6f));
    const auto outSpan = outHigh - outLow;
    for (int i = 0; i < validCount; ++i)
    {
        const auto normalized = juce::jlimit(0.0f, 1.0f, std::log1p(std::max(0.0f, input[(size_t) i])) / std::max(highLog, 1.0e-6f));
        out[(size_t) i] = outLow + normalized * outSpan;
    }
    return out;
}

struct TrailVertex
{
    juce::Point<float> projected;
    float depth = 0.0f;
    float size = 0.0f;
    juce::Colour colour;
    float alpha = 0.0f;
    float halo = 0.0f;
    float highlight = 0.0f;
};

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

float displayValueToUnit(float value)
{
    return juce::jlimit(0.0f, 1.0f, (value + 3.0f) / 6.0f);
}

float wrapUnit(float value)
{
    value = std::fmod(value, 1.0f);
    if (value < 0.0f)
        value += 1.0f;
    return value;
}

float frameNoise01(uint64_t frameId)
{
    auto value = frameId * 6364136223846793005ULL + 1442695040888963407ULL;
    value ^= value >> 33;
    value *= 0xff51afd7ed558ccdULL;
    value ^= value >> 33;
    return (float) (value & 0xffffULL) / 65535.0f;
}

template <typename T>
void movingAverageInPlace(std::vector<T>& values, int window)
{
    if (values.empty() || window <= 1)
        return;

    auto copy = values;
    const auto radius = window / 2;
    for (size_t i = 0; i < values.size(); ++i)
    {
        const auto start = (size_t) juce::jmax(0, (int) i - radius);
        const auto end = (size_t) juce::jmin((int) values.size() - 1, (int) i + radius);
        T sum = 0;
        for (size_t j = start; j <= end; ++j)
            sum += copy[j];
        values[i] = sum / (T) (end - start + 1);
    }
}

void applySlewLimit(std::vector<float>& values, float maxStep)
{
    if (values.size() < 2 || maxStep <= 0.0f)
        return;

    for (size_t i = 1; i < values.size(); ++i)
    {
        const auto delta = values[i] - values[i - 1];
        values[i] = values[i - 1] + juce::jlimit(-maxStep, maxStep, delta);
    }
}

float catmullRomSample(float p0, float p1, float p2, float p3, float t)
{
    const auto t2 = t * t;
    const auto t3 = t2 * t;
    return 0.5f * ((2.0f * p1)
                   + (-p0 + p2) * t
                   + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2
                   + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

void densifyTrailSeries(std::vector<float>& values, int subdivisions)
{
    if (values.size() < 3 || subdivisions <= 1)
        return;

    std::vector<float> dense;
    dense.reserve((values.size() - 1) * (size_t) subdivisions + 1u);

    for (size_t i = 0; i + 1 < values.size(); ++i)
    {
        const auto p0 = values[i == 0 ? 0 : i - 1];
        const auto p1 = values[i];
        const auto p2 = values[i + 1];
        const auto p3 = values[(i + 2) < values.size() ? i + 2 : values.size() - 1];

        for (int step = 0; step < subdivisions; ++step)
        {
            const auto t = (float) step / (float) subdivisions;
            dense.push_back(catmullRomSample(p0, p1, p2, p3, t));
        }
    }

    dense.push_back(values.back());
    values = std::move(dense);
}

template <size_t N>
std::array<bool, N> computeLowSignalMask(const std::array<float, N>& rmsHistory, int validCount, float cutoffDb)
{
    std::array<bool, N> mask {};
    if (validCount <= 0)
        return mask;

    cutoffDb = juce::jmax(0.0f, cutoffDb);
    if (cutoffDb <= 0.0f)
    {
        for (int i = 0; i < validCount; ++i)
            mask[(size_t) i] = true;
        return mask;
    }

    float peak = 0.0f;
    for (int i = 0; i < validCount; ++i)
        peak = juce::jmax(peak, rmsHistory[(size_t) i]);

    if (peak <= 1.0e-6f)
        return mask;

    for (int i = 0; i < validCount; ++i)
    {
        const auto ratio = juce::jmax(rmsHistory[(size_t) i], 1.0e-6f) / peak;
        const auto rmsDb = 20.0f * std::log10(ratio);
        mask[(size_t) i] = rmsDb >= -cutoffDb;
    }

    if (validCount >= 3)
    {
        auto expanded = mask;
        for (int i = 1; i < validCount; ++i)
            expanded[(size_t) i] = expanded[(size_t) i] || mask[(size_t) (i - 1)];
        for (int i = 0; i < validCount - 1; ++i)
            expanded[(size_t) i] = expanded[(size_t) i] || mask[(size_t) (i + 1)];
        mask = expanded;
    }

    return mask;
}

juce::Colour synestheticWidebandColour(float value, float alpha)
{
    struct ColourStop { float position; juce::Colour colour; };
    static const std::array<ColourStop, 9> stops {{
        { 0.00f, juce::Colour::fromRGB(229, 37, 53) },
        { 0.12f, juce::Colour::fromRGB(255, 117, 41) },
        { 0.24f, juce::Colour::fromRGB(255, 222, 68) },
        { 0.36f, juce::Colour::fromRGB(72, 220, 93) },
        { 0.50f, juce::Colour::fromRGB(34, 211, 191) },
        { 0.64f, juce::Colour::fromRGB(44, 131, 255) },
        { 0.78f, juce::Colour::fromRGB(118, 84, 255) },
        { 0.90f, juce::Colour::fromRGB(220, 79, 255) },
        { 1.00f, juce::Colour::fromRGB(229, 37, 53) },
    }};

    value = juce::jlimit(0.0f, 1.0f, value);
    for (size_t i = 1; i < stops.size(); ++i)
    {
        if (value <= stops[i].position)
        {
            const auto range = std::max(stops[i].position - stops[i - 1].position, 1.0e-6f);
            const auto t = (value - stops[i - 1].position) / range;
            return stops[i - 1].colour.interpolatedWith(stops[i].colour, t).withAlpha(alpha);
        }
    }

    return stops.back().colour.withAlpha(alpha);
}

juce::Colour organicNodeColour(float hue, float saturation, float brightness, float alpha)
{
    const auto base = juce::Colour::fromHSV(
        wrapUnit(hue),
        juce::jlimit(0.0f, 1.0f, saturation),
        juce::jlimit(0.0f, 1.0f, brightness),
        alpha);
    const auto wideband = synestheticWidebandColour(hue, alpha);
    return base.interpolatedWith(wideband, 0.42f);
}

juce::Colour softenColour(juce::Colour colour, float amount, float alpha)
{
    return colour.interpolatedWith(juce::Colours::white, juce::jlimit(0.0f, 1.0f, amount)).withAlpha(alpha);
}

float remapToUnit(float value, float low, float high)
{
    const auto span = std::max(high - low, 1.0e-6f);
    return (value - low) / span;
}

float blendModeValue(VisualizerPanel::NormalizeMode mode, float zscoreValue, float fixedValue)
{
    switch (mode)
    {
        case VisualizerPanel::NormalizeMode::zscore:
            return zscoreValue;
        case VisualizerPanel::NormalizeMode::fixed:
            return fixedValue;
        case VisualizerPanel::NormalizeMode::hybrid:
        default:
            return 0.82f * fixedValue + 0.18f * zscoreValue;
    }
}

float blendDisplayValue(VisualizerPanel::NormalizeMode mode, float zscoreValue, float fixedValue)
{
    switch (mode)
    {
        case VisualizerPanel::NormalizeMode::zscore:
            return zscoreValue;
        case VisualizerPanel::NormalizeMode::fixed:
            return fixedValue;
        case VisualizerPanel::NormalizeMode::hybrid:
        default:
            return 0.55f * fixedValue + 0.45f * zscoreValue;
    }
}

enum class FeatureChannel
{
    rms,
    centroid,
    bandwidth,
    rolloff,
    flatness,
    flux,
    onset,
    dominant,
    pitch,
    loudness,
    chroma,
    entropy,
    contrast,
    mfcc1,
    mfcc2,
    transient,
    spectralMotion,
    tonalStability,
    textureDensity,
    lowHighBalance,
    envelope,
};

struct WeightedFeature
{
    FeatureChannel channel;
    float weight = 1.0f;
};

using FeatureMix = std::array<WeightedFeature, 3>;

constexpr FeatureMix mix(FeatureChannel a, float aw = 1.0f, FeatureChannel b = FeatureChannel::rms, float bw = 0.0f, FeatureChannel c = FeatureChannel::rms, float cw = 0.0f)
{
    return {{{ a, aw }, { b, bw }, { c, cw }}};
}

struct MappingPreset
{
    FeatureMix x;
    FeatureMix y;
    FeatureMix z;
    FeatureMix colour;
    FeatureMix size;
};

constexpr std::array<MappingPreset, presets.size()> mappingPresets {{
    { mix(FeatureChannel::chroma, 0.65f, FeatureChannel::pitch, 0.35f), mix(FeatureChannel::loudness, 0.45f, FeatureChannel::mfcc1, 0.35f, FeatureChannel::tonalStability, 0.20f), mix(FeatureChannel::transient, 0.70f, FeatureChannel::spectralMotion, 0.30f), mix(FeatureChannel::loudness), mix(FeatureChannel::envelope, 0.70f, FeatureChannel::transient, 0.30f) },
    { mix(FeatureChannel::spectralMotion, 0.70f, FeatureChannel::flux, 0.30f), mix(FeatureChannel::mfcc1, 0.65f, FeatureChannel::mfcc2, 0.35f), mix(FeatureChannel::textureDensity, 0.75f, FeatureChannel::entropy, 0.25f), mix(FeatureChannel::pitch), mix(FeatureChannel::flux, 0.65f, FeatureChannel::onset, 0.35f) },
    { mix(FeatureChannel::lowHighBalance, 0.70f, FeatureChannel::chroma, 0.30f), mix(FeatureChannel::tonalStability, 0.75f, FeatureChannel::contrast, 0.25f), mix(FeatureChannel::centroid, 0.65f, FeatureChannel::rolloff, 0.35f), mix(FeatureChannel::chroma), mix(FeatureChannel::contrast, 0.55f, FeatureChannel::rms, 0.45f) },
    { mix(FeatureChannel::transient, 0.80f, FeatureChannel::flux, 0.20f), mix(FeatureChannel::envelope, 0.75f, FeatureChannel::loudness, 0.25f), mix(FeatureChannel::bandwidth, 0.65f, FeatureChannel::rolloff, 0.35f), mix(FeatureChannel::dominant), mix(FeatureChannel::transient) },
    { mix(FeatureChannel::pitch, 0.65f, FeatureChannel::chroma, 0.35f), mix(FeatureChannel::contrast, 0.60f, FeatureChannel::mfcc1, 0.40f), mix(FeatureChannel::bandwidth, 0.55f, FeatureChannel::lowHighBalance, 0.45f), mix(FeatureChannel::loudness), mix(FeatureChannel::textureDensity, 0.60f, FeatureChannel::rms, 0.40f) },
    { mix(FeatureChannel::pitch), mix(FeatureChannel::envelope), mix(FeatureChannel::spectralMotion), mix(FeatureChannel::centroid), mix(FeatureChannel::envelope) },
    { mix(FeatureChannel::chroma, 0.70f, FeatureChannel::pitch, 0.30f), mix(FeatureChannel::mfcc1, 0.60f, FeatureChannel::mfcc2, 0.40f), mix(FeatureChannel::flux, 0.60f, FeatureChannel::onset, 0.40f), mix(FeatureChannel::loudness), mix(FeatureChannel::rms) },
    { mix(FeatureChannel::onset, 0.70f, FeatureChannel::flux, 0.30f), mix(FeatureChannel::centroid), mix(FeatureChannel::flatness, 0.60f, FeatureChannel::contrast, 0.40f), mix(FeatureChannel::dominant), mix(FeatureChannel::rms) },
    { mix(FeatureChannel::mfcc1), mix(FeatureChannel::mfcc2), mix(FeatureChannel::entropy, 0.65f, FeatureChannel::flatness, -0.35f), mix(FeatureChannel::pitch), mix(FeatureChannel::onset) },
    { mix(FeatureChannel::pitch, 0.70f, FeatureChannel::chroma, 0.30f), mix(FeatureChannel::contrast, 0.60f, FeatureChannel::mfcc1, 0.40f), mix(FeatureChannel::bandwidth, 0.65f, FeatureChannel::rolloff, 0.35f), mix(FeatureChannel::flux), mix(FeatureChannel::flatness) },
}};

float mixWeightScale(const FeatureMix& featureMix)
{
    float total = 0.0f;
    for (const auto& part : featureMix)
        total += std::abs(part.weight);
    return total > 1.0e-5f ? 1.0f / total : 1.0f;
}

juce::String axisLabel(const char* label, const char* suffix)
{
    return juce::String(label) + " " + suffix;
}

float paddedAxisLow(float low, float high)
{
    auto span = high - low;
    if (std::abs(span) < 0.25f)
    {
        const auto center = 0.5f * (low + high);
        low = center - 0.125f;
        high = center + 0.125f;
        span = high - low;
    }
    return juce::jlimit(-6.0f, 6.0f, low - span * 0.10f);
}

float paddedAxisHigh(float low, float high)
{
    auto span = high - low;
    if (std::abs(span) < 0.25f)
    {
        const auto center = 0.5f * (low + high);
        low = center - 0.125f;
        high = center + 0.125f;
        span = high - low;
    }
    return juce::jlimit(-6.0f, 6.0f, high + span * 0.10f);
}
}

void VisualizerPanel::setSnapshot(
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
    float nextAxisMaxZ)
{
    snapshot = nextSnapshot;
    presetIndex = juce::jlimit(0, (int) presets.size() - 1, nextPresetIndex);
    zoom = juce::jlimit(0.55f, 2.5f, nextZoom);
    orbitAngle = nextOrbitAngle;
    normalizeMode = nextNormalizeMode;
    frameMode = nextFrameMode;
    curveAmount = juce::jlimit(0.0f, 1.0f, nextCurveAmount);
    traceGlowSize = juce::jlimit(0.1f, 10.0f, nextTraceGlowSize);
    traceDecayLength = juce::jlimit(0.1f, 8.0f, nextTraceDecayLength);
    motionAmount = juce::jlimit(0.0f, 1.0f, nextMotionAmount);
    lifeAmount = juce::jlimit(0.0f, 1.0f, nextLifeAmount);
    bloomAmount = juce::jlimit(0.0f, 1.0f, nextBloomAmount);
    depthAmount = juce::jlimit(0.0f, 1.0f, nextDepthAmount);
    reactivityAmount = juce::jlimit(0.0f, 1.0f, nextReactivityAmount);
    axisMinX = std::min(nextAxisMinX, nextAxisMaxX - 0.1f);
    axisMaxX = std::max(nextAxisMaxX, axisMinX + 0.1f);
    axisMinY = std::min(nextAxisMinY, nextAxisMaxY - 0.1f);
    axisMaxY = std::max(nextAxisMaxY, axisMinY + 0.1f);
    axisMinZ = std::min(nextAxisMinZ, nextAxisMaxZ - 0.1f);
    axisMaxZ = std::max(nextAxisMaxZ, axisMinZ + 0.1f);
    repaint();
}

void VisualizerPanel::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();
    g.setColour(panel);
    g.fillRoundedRectangle(bounds, 18.0f);
    g.setColour(outline);
    g.drawRoundedRectangle(bounds.reduced(0.5f), 18.0f, 1.0f);

    auto content = bounds.reduced(14.0f);
    drawScene(g, content);
}

void VisualizerPanel::updateObservedAxisBounds(const std::vector<float>& xValues, const std::vector<float>& yValues, const std::vector<float>& zValues) const
{
    const auto count = std::min({ xValues.size(), yValues.size(), zValues.size() });
    if (count == 0)
        return;

    auto next = observedAxisBounds;
    if (! next.valid)
    {
        for (size_t i = 0; i < count; ++i)
        {
            if (std::isfinite(xValues[i]) && std::isfinite(yValues[i]) && std::isfinite(zValues[i]))
            {
                next.xMin = next.xMax = xValues[i];
                next.yMin = next.yMax = yValues[i];
                next.zMin = next.zMax = zValues[i];
                next.valid = true;
                break;
            }
        }
    }

    if (! next.valid)
        return;

    auto updateAxis = [](float value, float& low, float& high) {
        if (! std::isfinite(value))
            return;
        low = std::min(low, value);
        high = std::max(high, value);
    };

    for (size_t i = 0; i < count; ++i)
    {
        updateAxis(xValues[i], next.xMin, next.xMax);
        updateAxis(yValues[i], next.yMin, next.yMax);
        updateAxis(zValues[i], next.zMin, next.zMax);
    }

    observedAxisBounds = next;
}

void VisualizerPanel::resetTrailVisualCache() const noexcept
{
    cachedTrailFrameIds.fill(0);
    cachedTrailHueNorms.fill(0.5f);
    cachedTrailSaturationNorms.fill(0.78f);
    cachedTrailBrightnessNorms.fill(0.82f);
    cachedTrailSizeNorms.fill(0.35f);
    cachedTrailIntensityNorms.fill(0.3f);
}

void VisualizerPanel::drawScene(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    g.setColour(panelAlt);
    g.fillRoundedRectangle(bounds, 14.0f);
    g.setColour(outline.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds, 14.0f, 1.0f);

    if (snapshot.latestFrameId < lastSnapshotFrameId)
        resetTrailVisualCache();
    lastSnapshotFrameId = snapshot.latestFrameId;

    const auto valid = snapshot.validHistoryPoints;
    if (valid <= 1)
        return;

    auto legend = bounds.removeFromBottom(18.0f);
    auto sceneBounds = bounds.reduced(6.0f, 6.0f);

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(sceneBounds.getSmallestIntegerContainer());

        const auto fftLoad = juce::jlimit(0.0f, 1.0f, ((float) snapshot.fftSize - 512.0f) / (8192.0f - 512.0f));
        const auto organicCurve = juce::jlimit(0.0f, 1.0f, 0.58f * curveAmount + 0.42f * motionAmount);
        const auto loadShedding = juce::jlimit(0.0f, 1.0f, 0.55f * fftLoad + 0.30f * curveAmount + 0.15f * motionAmount);
        const auto glow01 = juce::jlimit(0.0f, 1.0f, (traceGlowSize - 0.1f) / 9.9f);
        const auto renderGlow = std::pow(glow01, 1.42f);
        const auto renderBloom = std::pow(juce::jlimit(0.0f, 1.0f, bloomAmount), 1.55f);
        const auto baseWindow = juce::jlimit(3, 11, 3 + (int) std::round(organicCurve * 8.0f));
        const auto rmsSmooth = movingAverageHistory(snapshot.rmsHistory, valid, juce::jmax(3, baseWindow - 2));
        const auto centroidSmooth = movingAverageHistory(snapshot.centroidHistory, valid, baseWindow);
        const auto bandwidthSmooth = movingAverageHistory(snapshot.bandwidthHistory, valid, baseWindow);
        const auto rolloffSmooth = movingAverageHistory(snapshot.rolloffHistory, valid, baseWindow);
        const auto flatnessSmooth = movingAverageHistory(snapshot.flatnessHistory, valid, juce::jmax(3, baseWindow - 2));
        const auto fluxSmooth = movingAverageHistory(snapshot.fluxHistory, valid, baseWindow);
        const auto onsetSmooth = movingAverageHistory(snapshot.onsetHistory, valid, baseWindow);
        const auto dominantSmooth = movingAverageHistory(snapshot.dominantHzHistory, valid, juce::jmin(15, baseWindow + 2));
        const auto pitchSmooth = movingAverageHistory(snapshot.pitchHzHistory, valid, juce::jmin(17, baseWindow + 4));
        const auto spectralLoudnessSmooth = movingAverageHistory(snapshot.spectralLoudnessHistory, valid, baseWindow);
        const auto chromaMeanSmooth = movingAverageHistory(snapshot.chromaMeanHistory, valid, baseWindow);
        const auto chromaEntropySmooth = movingAverageHistory(snapshot.chromaEntropyHistory, valid, baseWindow);
        const auto contrastSmooth = movingAverageHistory(snapshot.contrastHistory, valid, baseWindow);
        const auto mfcc1Smooth = movingAverageHistory(snapshot.mfcc1History, valid, juce::jmax(3, baseWindow - 2));
        const auto mfcc2Smooth = movingAverageHistory(snapshot.mfcc2History, valid, juce::jmax(3, baseWindow - 2));
        const auto envelopeSmooth = movingAverageHistory(snapshot.envelopeHistory, valid, juce::jmax(3, baseWindow - 2));
        const auto transientSmooth = movingAverageHistory(snapshot.transientEnergyHistory, valid, juce::jmax(3, baseWindow - 2));
        const auto spectralMotionSmooth = movingAverageHistory(snapshot.spectralMotionHistory, valid, baseWindow);
        const auto tonalStabilitySmooth = movingAverageHistory(snapshot.tonalStabilityHistory, valid, baseWindow);
        const auto textureDensitySmooth = movingAverageHistory(snapshot.textureDensityHistory, valid, baseWindow);
        const auto lowHighBalanceSmooth = movingAverageHistory(snapshot.lowHighBalanceHistory, valid, baseWindow);

        const auto rmsZ = clipToRange(zscoreHistory(rmsSmooth, valid), valid, -3.0f, 3.0f);
        const auto centroidZ = clipToRange(zscoreHistory(centroidSmooth, valid), valid, -3.0f, 3.0f);
        const auto bandwidthZ = clipToRange(zscoreHistory(bandwidthSmooth, valid), valid, -3.0f, 3.0f);
        const auto rolloffZ = clipToRange(zscoreHistory(rolloffSmooth, valid), valid, -3.0f, 3.0f);
        const auto flatnessZ = clipToRange(zscoreHistory(flatnessSmooth, valid), valid, -3.0f, 3.0f);
        const auto fluxZ = clipToRange(zscoreHistory(fluxSmooth, valid), valid, -3.0f, 3.0f);
        const auto onsetZ = clipToRange(zscoreHistory(onsetSmooth, valid), valid, -3.0f, 3.0f);
        const auto dominantZ = clipToRange(zscoreHistory(dominantSmooth, valid), valid, -3.0f, 3.0f);
        const auto pitchZ = clipToRange(zscoreHistory(pitchSmooth, valid), valid, -3.0f, 3.0f);
        const auto spectralLoudnessZ = clipToRange(zscoreHistory(spectralLoudnessSmooth, valid), valid, -3.0f, 3.0f);
        const auto chromaMeanZ = clipToRange(zscoreHistory(chromaMeanSmooth, valid), valid, -3.0f, 3.0f);
        const auto chromaEntropyZ = clipToRange(zscoreHistory(chromaEntropySmooth, valid), valid, -3.0f, 3.0f);
        const auto contrastZ = clipToRange(zscoreHistory(contrastSmooth, valid), valid, -3.0f, 3.0f);
        const auto mfcc1Z = clipToRange(zscoreHistory(mfcc1Smooth, valid), valid, -3.0f, 3.0f);
        const auto mfcc2Z = clipToRange(zscoreHistory(mfcc2Smooth, valid), valid, -3.0f, 3.0f);
        const auto envelopeZ = clipToRange(zscoreHistory(envelopeSmooth, valid), valid, -3.0f, 3.0f);
        const auto transientZ = clipToRange(zscoreHistory(transientSmooth, valid), valid, -3.0f, 3.0f);
        const auto spectralMotionZ = clipToRange(zscoreHistory(spectralMotionSmooth, valid), valid, -3.0f, 3.0f);
        const auto tonalStabilityZ = clipToRange(zscoreHistory(tonalStabilitySmooth, valid), valid, -3.0f, 3.0f);
        const auto textureDensityZ = clipToRange(zscoreHistory(textureDensitySmooth, valid), valid, -3.0f, 3.0f);
        const auto lowHighBalanceZ = clipToRange(zscoreHistory(lowHighBalanceSmooth, valid), valid, -3.0f, 3.0f);
        const auto centroidFixed = mapLogHzRange(centroidSmooth, valid, 80.0f, std::max(6000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto bandwidthFixed = mapLogHzRange(bandwidthSmooth, valid, 80.0f, std::max(8000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto rolloffFixed = mapLogHzRange(rolloffSmooth, valid, 120.0f, std::max(10000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto flatnessFixed = mapLinearRange(flatnessSmooth, valid, 0.0f, 1.0f, -3.0f, 3.0f);
        const auto fluxFixed = mapLinearRange(fluxSmooth, valid, 0.0f, 0.8f, -3.0f, 3.0f);
        const auto onsetFixed = mapLinearRange(onsetSmooth, valid, 0.0f, 6.0f, -3.0f, 3.0f);
        const auto dominantFixed = mapLogHzRange(dominantSmooth, valid, 80.0f, std::max(6000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto pitchFixed = mapLogHzRange(pitchSmooth, valid, 50.0f, 2000.0f, -3.0f, 3.0f);
        const auto spectralLoudnessFixed = mapLinearRange(spectralLoudnessSmooth, valid, -85.0f, 10.0f, -3.0f, 3.0f);
        const auto chromaMeanFixed = mapLog1pRange(chromaMeanSmooth, valid, 8.0f, -3.0f, 3.0f);
        const auto chromaEntropyFixed = mapLinearRange(chromaEntropySmooth, valid, 0.0f, 3.6f, -3.0f, 3.0f);
        const auto contrastFixed = mapLinearRange(contrastSmooth, valid, 0.0f, 2.8f, -3.0f, 3.0f);
        const auto mfcc1Fixed = mapLinearRange(mfcc1Smooth, valid, -80.0f, 80.0f, -3.0f, 3.0f);
        const auto mfcc2Fixed = mapLinearRange(mfcc2Smooth, valid, -80.0f, 80.0f, -3.0f, 3.0f);
        const auto rmsFixed = mapLog1pRange(rmsSmooth, valid, 0.5f, -3.0f, 3.0f);
        const auto envelopeFixed = mapLog1pRange(envelopeSmooth, valid, 0.75f, -3.0f, 3.0f);
        const auto transientFixed = mapLinearRange(transientSmooth, valid, 0.0f, 1.0f, -3.0f, 3.0f);
        const auto spectralMotionFixed = mapLinearRange(spectralMotionSmooth, valid, 0.0f, 1.0f, -3.0f, 3.0f);
        const auto tonalStabilityFixed = mapLinearRange(tonalStabilitySmooth, valid, 0.0f, 1.0f, -3.0f, 3.0f);
        const auto textureDensityFixed = mapLinearRange(textureDensitySmooth, valid, 0.0f, 1.0f, -3.0f, 3.0f);
        const auto lowHighBalanceFixed = mapLinearRange(lowHighBalanceSmooth, valid, -1.0f, 1.0f, -3.0f, 3.0f);
        const auto activeMask = computeLowSignalMask(rmsSmooth, valid, juce::jmap(lifeAmount, 18.0f, 34.0f));

        auto featureValue = [&](FeatureChannel channel, int i, bool displayValue) -> float {
            auto value = [&](const auto& z, const auto& fixed) {
                return displayValue
                    ? blendDisplayValue(normalizeMode, z[(size_t) i], fixed[(size_t) i])
                    : blendModeValue(normalizeMode, z[(size_t) i], fixed[(size_t) i]);
            };

            switch (channel)
            {
                case FeatureChannel::rms: return displayValue ? blendDisplayValue(normalizeMode, std::abs(rmsZ[(size_t) i]), rmsSmooth[(size_t) i]) : blendModeValue(normalizeMode, rmsZ[(size_t) i], rmsFixed[(size_t) i]);
                case FeatureChannel::centroid: return value(centroidZ, centroidFixed);
                case FeatureChannel::bandwidth: return value(bandwidthZ, bandwidthFixed);
                case FeatureChannel::rolloff: return value(rolloffZ, rolloffFixed);
                case FeatureChannel::flatness: return value(flatnessZ, flatnessFixed);
                case FeatureChannel::flux: return value(fluxZ, fluxFixed);
                case FeatureChannel::onset: return value(onsetZ, onsetFixed);
                case FeatureChannel::dominant: return value(dominantZ, dominantFixed);
                case FeatureChannel::pitch: return value(pitchZ, pitchFixed);
                case FeatureChannel::loudness: return value(spectralLoudnessZ, spectralLoudnessFixed);
                case FeatureChannel::chroma: return value(chromaMeanZ, chromaMeanFixed);
                case FeatureChannel::entropy: return value(chromaEntropyZ, chromaEntropyFixed);
                case FeatureChannel::contrast: return value(contrastZ, contrastFixed);
                case FeatureChannel::mfcc1: return value(mfcc1Z, mfcc1Fixed);
                case FeatureChannel::mfcc2: return value(mfcc2Z, mfcc2Fixed);
                case FeatureChannel::envelope: return value(envelopeZ, envelopeFixed);
                case FeatureChannel::transient: return value(transientZ, transientFixed);
                case FeatureChannel::spectralMotion: return value(spectralMotionZ, spectralMotionFixed);
                case FeatureChannel::tonalStability: return value(tonalStabilityZ, tonalStabilityFixed);
                case FeatureChannel::textureDensity: return value(textureDensityZ, textureDensityFixed);
                case FeatureChannel::lowHighBalance: return value(lowHighBalanceZ, lowHighBalanceFixed);
            }
            return 0.0f;
        };

        auto mixValue = [&](const FeatureMix& featureMix, int i, bool displayValue) {
            float result = 0.0f;
            for (const auto& part : featureMix)
                result += part.weight * featureValue(part.channel, i, displayValue);
            return result * mixWeightScale(featureMix);
        };

        const auto adaptiveMaxTrailPoints = juce::jlimit(
            minRenderedTrailPoints,
            maxRenderedTrailPoints,
            maxRenderedTrailPoints - (int) std::round(loadShedding * (float) (maxRenderedTrailPoints - minRenderedTrailPoints)));
        const auto traceWindowCount = juce::jmin(valid, adaptiveMaxTrailPoints);
        const auto traceStart = juce::jmax(0, valid - traceWindowCount);

        const auto center = sceneBounds.getCentre();
        const auto sceneRadius = std::min(sceneBounds.getWidth(), sceneBounds.getHeight()) * juce::jmap(depthAmount, 0.27f, 0.36f) * zoom;
        const auto yaw = orbitAngle;
        const auto pitchAngle = juce::jmap(depthAmount, 0.24f, 0.52f);
        const auto cosYaw = std::cos(yaw);
        const auto sinYaw = std::sin(yaw);
        const auto cosPitch = std::cos(pitchAngle);
        const auto sinPitch = std::sin(pitchAngle);
        const auto cameraDistance = juce::jmap(depthAmount, 5.6f, 3.6f);
        const auto cubeScale = juce::jmap(depthAmount, 1.9f, 2.55f);
        auto projectCubePoint = [&](Vec3 point) {
            const auto localX = (point.x - 0.5f) * cubeScale;
            const auto localY = (point.y - 0.5f) * cubeScale;
            const auto localZ = (point.z - 0.5f) * cubeScale;

            const auto rotatedX = localX * cosYaw - localZ * sinYaw;
            const auto rotatedZ = localX * sinYaw + localZ * cosYaw;
            const auto rotatedY = localY * cosPitch - rotatedZ * sinPitch;
            const auto depth = localY * sinPitch + rotatedZ * cosPitch;
            const auto perspective = cameraDistance / (cameraDistance - depth);

            return TrailVertex {
                juce::Point<float>(
                    center.x + rotatedX * sceneRadius * perspective,
                    center.y - rotatedY * sceneRadius * perspective),
                depth,
                perspective,
                {},
                0.0f
            };
        };

        std::vector<int> traceIndices;
        traceIndices.reserve((size_t) traceWindowCount);
        for (int i = traceStart; i < valid; ++i)
        {
            if (activeMask[(size_t) i])
                traceIndices.push_back(i);
        }
        if (traceIndices.size() < 2)
        {
            traceIndices.clear();
            for (int i = traceStart; i < valid; ++i)
                traceIndices.push_back(i);
        }

        const auto traceCount = (int) traceIndices.size();
        std::vector<float> xSeries((size_t) traceCount);
        std::vector<float> ySeries((size_t) traceCount);
        std::vector<float> zSeries((size_t) traceCount);
        std::vector<float> colorSeries((size_t) traceCount);
        std::vector<float> saturationSeries((size_t) traceCount);
        std::vector<float> brightnessSeries((size_t) traceCount);
        std::vector<float> sizeSeries((size_t) traceCount);
        std::vector<float> intensitySeries((size_t) traceCount);

        for (int tracePos = 0; tracePos < traceCount; ++tracePos)
        {
            const auto i = traceIndices[(size_t) tracePos];
            const auto& mapping = mappingPresets[(size_t) presetIndex];
            const auto responseScale = juce::jmap(reactivityAmount, 0.58f, 1.18f);
            const auto x = mixValue(mapping.x, i, false) * responseScale;
            const auto y = mixValue(mapping.y, i, false) * responseScale;
            const auto z = mixValue(mapping.z, i, false) * responseScale;
            const auto frameId = snapshot.frameIds[(size_t) i];
            const auto cacheSlot = frameId > 0 ? (size_t) (frameId % (uint64_t) LiveFeatureExtractor::historyPoints) : (size_t) i;

            if (frameId == 0 || cachedTrailFrameIds[cacheSlot] != frameId)
            {
                const auto baseColourNorm = displayValueToUnit(mixValue(mapping.colour, i, true));
                const auto mappedSizeNorm = displayValueToUnit(mixValue(mapping.size, i, true));
                const auto envelopeNorm = juce::jlimit(0.0f, 1.0f, std::sqrt(juce::jmax(0.0f, snapshot.envelopeHistory[(size_t) i]) / 0.45f));
                const auto transientNorm = juce::jlimit(0.0f, 1.0f, snapshot.transientEnergyHistory[(size_t) i]);
                const auto rmsLevelNorm = juce::jlimit(0.0f, 1.0f, std::sqrt(juce::jmax(0.0f, rmsSmooth[(size_t) i]) / 0.24f));
                const auto loudnessNorm = juce::jlimit(
                    0.0f,
                    1.0f,
                    0.58f * displayValueToUnit(spectralLoudnessFixed[(size_t) i])
                        + 0.42f * displayValueToUnit(std::abs(spectralLoudnessZ[(size_t) i])));
                const auto audioLevelNorm = juce::jlimit(0.0f, 1.0f, 0.62f * rmsLevelNorm + 0.38f * loudnessNorm);
                const auto motionNorm = displayValueToUnit(spectralMotionZ[(size_t) i]);
                const auto textureNorm = juce::jlimit(0.0f, 1.0f, snapshot.textureDensityHistory[(size_t) i]);
                const auto tonalNorm = juce::jlimit(0.0f, 1.0f, snapshot.tonalStabilityHistory[(size_t) i]);
                const auto balanceNorm = juce::jlimit(0.0f, 1.0f, (snapshot.lowHighBalanceHistory[(size_t) i] + 1.0f) * 0.5f);
                const auto chromaNorm = displayValueToUnit(chromaMeanZ[(size_t) i]);
                const auto randomAccent = frameNoise01(frameId);
                const auto activityNorm = juce::jlimit(
                    0.0f,
                    1.0f,
                    0.34f * audioLevelNorm + 0.22f * transientNorm + 0.18f * envelopeNorm + 0.14f * motionNorm + 0.12f * textureNorm);
                const auto hueSpread = juce::jmap(renderBloom, 0.22f, 0.46f) + juce::jmap(reactivityAmount, 0.04f, 0.17f);
                const auto hue = wrapUnit(
                    baseColourNorm
                    + hueSpread * (0.38f * motionNorm + 0.25f * balanceNorm + 0.24f * chromaNorm + 0.19f * transientNorm + 0.12f * textureNorm - 0.58f)
                    + (randomAccent - 0.5f) * juce::jmap(motionAmount, 0.025f, 0.10f));
                const auto saturation = juce::jlimit(
                    0.48f,
                    1.0f,
                    0.66f + 0.24f * textureNorm + 0.15f * transientNorm + 0.10f * renderBloom - 0.08f * tonalNorm);
                const auto brightness = juce::jlimit(
                    0.36f,
                    1.0f,
                    0.48f + 0.22f * envelopeNorm + 0.18f * transientNorm + 0.17f * loudnessNorm + 0.08f * renderBloom);
                const auto generatedSizeNorm = juce::jlimit(
                    0.0f,
                    1.0f,
                    0.52f * audioLevelNorm + 0.18f * mappedSizeNorm + 0.16f * transientNorm + 0.09f * envelopeNorm + 0.05f * motionNorm);

                cachedTrailFrameIds[cacheSlot] = frameId;
                cachedTrailHueNorms[cacheSlot] = hue;
                cachedTrailSaturationNorms[cacheSlot] = saturation;
                cachedTrailBrightnessNorms[cacheSlot] = brightness;
                cachedTrailSizeNorms[cacheSlot] = generatedSizeNorm;
                cachedTrailIntensityNorms[cacheSlot] = activityNorm;
            }

            xSeries[(size_t) tracePos] = x;
            ySeries[(size_t) tracePos] = y;
            zSeries[(size_t) tracePos] = z;
            colorSeries[(size_t) tracePos] = cachedTrailHueNorms[cacheSlot];
            saturationSeries[(size_t) tracePos] = cachedTrailSaturationNorms[cacheSlot];
            brightnessSeries[(size_t) tracePos] = cachedTrailBrightnessNorms[cacheSlot];
            sizeSeries[(size_t) tracePos] = cachedTrailSizeNorms[cacheSlot];
            intensitySeries[(size_t) tracePos] = cachedTrailIntensityNorms[cacheSlot];
        }

        if (traceCount > 2)
        {
            const auto curveSmoothing = juce::jlimit(3, 11, 3 + (int) std::round(organicCurve * 8.0f));
            const auto qualitySubdivisions = 1 + (int) std::round(organicCurve * 3.0f);
            const auto subdivisionBudget = juce::jlimit(1, 4, 4 - (int) std::round(loadShedding * 3.0f));
            const auto subdivisions = juce::jlimit(1, subdivisionBudget, qualitySubdivisions);
            const auto slewLimit = juce::jmap(motionAmount, 0.0f, 1.0f, 0.44f, 0.16f);

            movingAverageInPlace(xSeries, curveSmoothing);
            movingAverageInPlace(ySeries, curveSmoothing);
            movingAverageInPlace(zSeries, curveSmoothing);

            applySlewLimit(xSeries, slewLimit);
            applySlewLimit(ySeries, slewLimit);
            applySlewLimit(zSeries, slewLimit);

            densifyTrailSeries(xSeries, subdivisions);
            densifyTrailSeries(ySeries, subdivisions);
            densifyTrailSeries(zSeries, subdivisions);
            densifyTrailSeries(colorSeries, subdivisions);
            densifyTrailSeries(saturationSeries, subdivisions);
            densifyTrailSeries(brightnessSeries, subdivisions);
            densifyTrailSeries(sizeSeries, subdivisions);
            densifyTrailSeries(intensitySeries, subdivisions);
        }

        updateObservedAxisBounds(xSeries, ySeries, zSeries);

        const auto renderPointCount = (int) xSeries.size();
        const auto showAxesFrame = frameMode == FrameMode::axes;
        const auto showGhostFrame = frameMode == FrameMode::ghost;
        const auto showCompassFrame = frameMode == FrameMode::compass;

        std::vector<TrailVertex> trail;
        trail.reserve((size_t) renderPointCount);

        auto makePoint = [&](int traceIndex) {
            const auto localIndex = (size_t) traceIndex;
            auto projectedPoint = projectCubePoint({
                remapToUnit(xSeries[localIndex], axisMinX, axisMaxX),
                remapToUnit(ySeries[localIndex], axisMinY, axisMaxY),
                remapToUnit(zSeries[localIndex], axisMinZ, axisMaxZ)
            });

            const auto progress = (float) traceIndex / (float) juce::jmax(1, renderPointCount - 1);
            const auto age01 = 1.0f - progress;
            const auto effectiveDecay = traceDecayLength * juce::jmap(lifeAmount, 0.62f, 1.92f);
            const auto fade01 = std::pow(juce::jlimit(0.0f, 1.0f, 1.0f - age01 / juce::jmax(0.1f, effectiveDecay)), juce::jmap(lifeAmount, 1.55f, 0.82f));
            const auto alpha = juce::jlimit(0.025f, 0.88f, (0.52f + 0.22f * renderBloom) * fade01);
            const auto sizeNorm = juce::jlimit(0.0f, 1.0f, sizeSeries[localIndex]);
            const auto colourNorm = wrapUnit(colorSeries[localIndex]);
            const auto saturationNorm = juce::jlimit(0.0f, 1.0f, saturationSeries[localIndex]);
            const auto brightnessNorm = juce::jlimit(0.0f, 1.0f, brightnessSeries[localIndex]);
            const auto intensityNorm = juce::jlimit(0.0f, 1.0f, intensitySeries[localIndex]);
            const auto dynamicSizeNorm = std::pow(sizeNorm, 0.72f);
            const auto pointSize = juce::jmap(dynamicSizeNorm, 0.0f, 1.0f, 0.55f, 10.8f)
                * (0.44f + 1.08f * std::sqrt(fade01))
                * (0.48f + 0.46f * renderGlow + 0.54f * renderBloom + 0.30f * reactivityAmount);
            const auto nodeAlpha = juce::jlimit(0.035f, 0.95f, alpha * (0.72f + 0.32f * intensityNorm));

            return TrailVertex {
                projectedPoint.projected,
                projectedPoint.depth,
                pointSize * projectedPoint.size * (0.86f + 0.34f * intensityNorm),
                organicNodeColour(colourNorm, saturationNorm, brightnessNorm, nodeAlpha),
                nodeAlpha,
                juce::jlimit(0.0f, 1.0f, intensityNorm * (0.20f + 0.80f * renderBloom)),
                juce::jlimit(0.0f, 1.0f, (0.34f * sizeNorm + 0.66f * intensityNorm) * (0.16f + 0.84f * renderBloom))
            };
        };

        for (int traceIndex = 0; traceIndex < renderPointCount; ++traceIndex)
            trail.push_back(makePoint(traceIndex));

        const std::array<std::pair<int, int>, 12> cubeEdges {{
            { 0, 1 }, { 0, 2 }, { 0, 4 }, { 1, 3 }, { 1, 5 }, { 2, 3 },
            { 2, 6 }, { 3, 7 }, { 4, 5 }, { 4, 6 }, { 5, 7 }, { 6, 7 }
        }};
        const std::array<Vec3, 8> cubeCorners {{
            { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f },
            { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }
        }};

        const auto paneFill = showAxesFrame ? juce::Colour::fromRGBA(15, 22, 31, 30) : juce::Colour::fromRGBA(15, 22, 31, 12);
        const auto paneEdge = showAxesFrame ? juce::Colour::fromRGBA(179, 194, 214, 32) : juce::Colour::fromRGBA(179, 194, 214, 18);
        const std::array<std::array<int, 4>, 3> paneFaces {{
            { 0, 1, 3, 2 }, { 0, 2, 6, 4 }, { 0, 1, 5, 4 }
        }};
        if (showAxesFrame || showGhostFrame)
        {
            for (const auto& face : paneFaces)
            {
                juce::Path pane;
                pane.startNewSubPath(projectCubePoint(cubeCorners[(size_t) face[0]]).projected);
                for (size_t i = 1; i < face.size(); ++i)
                    pane.lineTo(projectCubePoint(cubeCorners[(size_t) face[i]]).projected);
                pane.closeSubPath();
                g.setColour(paneFill);
                g.fillPath(pane);
                g.setColour(paneEdge);
                g.strokePath(pane, juce::PathStrokeType(showAxesFrame ? 0.8f : 0.55f));
            }
        }

        auto drawPlaneGrid = [&](Vec3 origin, Vec3 axisA, Vec3 axisB, float minA, float maxA, float minB, float maxB)
        {
            g.setColour(juce::Colour::fromRGBA(217, 230, 255, 20));

            const auto roundedMinA = (int) std::floor(minA);
            const auto roundedMaxA = (int) std::ceil(maxA);
            for (int tick = roundedMinA; tick <= roundedMaxA; ++tick)
            {
                const auto u = juce::jlimit(0.0f, 1.0f, (float) (tick - minA) / std::max(maxA - minA, 1.0e-6f));
                const Vec3 a { origin.x + axisA.x * u, origin.y + axisA.y * u, origin.z + axisA.z * u };
                const Vec3 b { a.x + axisB.x, a.y + axisB.y, a.z + axisB.z };
                const auto pa = projectCubePoint(a).projected;
                const auto pb = projectCubePoint(b).projected;
                g.drawLine(pa.x, pa.y, pb.x, pb.y, 0.8f);
            }

            const auto roundedMinB = (int) std::floor(minB);
            const auto roundedMaxB = (int) std::ceil(maxB);
            for (int tick = roundedMinB; tick <= roundedMaxB; ++tick)
            {
                const auto u = juce::jlimit(0.0f, 1.0f, (float) (tick - minB) / std::max(maxB - minB, 1.0e-6f));
                const Vec3 a { origin.x + axisB.x * u, origin.y + axisB.y * u, origin.z + axisB.z * u };
                const Vec3 b { a.x + axisA.x, a.y + axisA.y, a.z + axisA.z };
                const auto pa = projectCubePoint(a).projected;
                const auto pb = projectCubePoint(b).projected;
                g.drawLine(pa.x, pa.y, pb.x, pb.y, 0.8f);
            }
        };

        if (showAxesFrame)
        {
            drawPlaneGrid({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, axisMinX, axisMaxX, axisMinY, axisMaxY);
            drawPlaneGrid({ 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, axisMinY, axisMaxY, axisMinZ, axisMaxZ);
            drawPlaneGrid({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, axisMinX, axisMaxX, axisMinZ, axisMaxZ);
        }

        if (showAxesFrame || showGhostFrame)
        {
            for (const auto& edge : cubeEdges)
            {
                const auto a = projectCubePoint(cubeCorners[(size_t) edge.first]).projected;
                const auto b = projectCubePoint(cubeCorners[(size_t) edge.second]).projected;
                auto edgeColour = outline.withAlpha(showAxesFrame ? 0.24f : 0.18f);
                if (showGhostFrame)
                {
                    if ((edge.first == 0 && edge.second == 1) || (edge.first == 2 && edge.second == 3) || (edge.first == 4 && edge.second == 5) || (edge.first == 6 && edge.second == 7))
                        edgeColour = juce::Colour::fromRGB(239, 82, 92).withAlpha(0.42f);
                    else if ((edge.first == 0 && edge.second == 2) || (edge.first == 1 && edge.second == 3) || (edge.first == 4 && edge.second == 6) || (edge.first == 5 && edge.second == 7))
                        edgeColour = juce::Colour::fromRGB(52, 209, 173).withAlpha(0.38f);
                    else
                        edgeColour = juce::Colour::fromRGB(94, 175, 255).withAlpha(0.40f);
                }

                g.setColour(edgeColour);
                g.drawLine(a.x, a.y, b.x, b.y, showGhostFrame ? 1.25f : 1.0f);
            }
        }

        auto drawAxis = [&](Vec3 axis, juce::String label, juce::Colour colour, float axisMin, float axisMax)
        {
            const auto start = projectCubePoint({ 0.0f, 0.0f, 0.0f }).projected;
            const auto end = projectCubePoint(axis).projected;
            g.setColour(juce::Colour::fromRGBA(236, 242, 252, 60));
            g.drawLine(start.x, start.y, end.x, end.y, 1.1f);
            g.setColour(softenColour(colour, 0.7f, 0.78f));
            g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
            g.drawText(label, juce::Rectangle<float>(end.x + 6.0f, end.y - 10.0f, 120.0f, 20.0f), juce::Justification::left);

            const auto roundedMin = (int) std::floor(axisMin);
            const auto roundedMax = (int) std::ceil(axisMax);
            for (int tickValue = roundedMin; tickValue <= roundedMax; ++tickValue)
            {
                const auto u = juce::jlimit(0.0f, 1.0f, (float) (tickValue - axisMin) / std::max(axisMax - axisMin, 1.0e-6f));
                Vec3 tickPoint {
                    axis.x * u,
                    axis.y * u,
                    axis.z * u
                };
                const auto projectedTick = projectCubePoint(tickPoint).projected;
                Vec3 tickOffsetAxis {
                    axis.y == 0.0f && axis.z == 0.0f ? 0.0f : 0.035f,
                    axis.x == 0.0f && axis.z == 0.0f ? 0.0f : 0.035f,
                    axis.x == 0.0f && axis.y == 0.0f ? 0.0f : 0.035f
                };
                const auto tickOffset = projectCubePoint({
                    juce::jlimit(0.0f, 1.0f, tickPoint.x + tickOffsetAxis.x),
                    juce::jlimit(0.0f, 1.0f, tickPoint.y + tickOffsetAxis.y),
                    juce::jlimit(0.0f, 1.0f, tickPoint.z + tickOffsetAxis.z)
                }).projected;

                g.setColour(juce::Colour::fromRGBA(232, 240, 250, 72));
                g.drawLine(projectedTick.x, projectedTick.y, tickOffset.x, tickOffset.y, 0.9f);

                g.setColour(muted.withAlpha(0.76f));
                g.setFont(juce::FontOptions(10.0f));
                g.drawText(
                    juce::String(tickValue),
                    juce::Rectangle<float>(tickOffset.x + 3.0f, tickOffset.y - 8.0f, 36.0f, 16.0f),
                    juce::Justification::left);
            }
        };

        if (showAxesFrame)
        {
            drawAxis({ 1.0f, 0.0f, 0.0f }, axisLabel(presets[(size_t) presetIndex].xLabel, "X"), accent, axisMinX, axisMaxX);
            drawAxis({ 0.0f, 1.0f, 0.0f }, axisLabel(presets[(size_t) presetIndex].yLabel, "Y"), juce::Colour::fromRGB(94, 175, 255), axisMinY, axisMaxY);
            drawAxis({ 0.0f, 0.0f, 1.0f }, axisLabel(presets[(size_t) presetIndex].zLabel, "Z"), warning, axisMinZ, axisMaxZ);
        }

        for (int i = 1; i < renderPointCount; ++i)
        {
            const auto& a = trail[(size_t) (i - 1)];
            const auto& b = trail[(size_t) i];
            const auto lineAlpha = juce::jmin(a.alpha, b.alpha);
            const auto lineEnergy = juce::jlimit(0.0f, 1.0f, (a.highlight + b.highlight) * 0.5f);
            const auto lineWidth = juce::jmap((a.size + b.size) * 0.5f, 1.4f, 5.2f, 0.65f, 1.92f)
                * (0.48f + 0.46f * renderGlow + 0.42f * renderBloom + 0.34f * lineEnergy);
            g.setColour(a.colour.interpolatedWith(b.colour, 0.5f).withAlpha(lineAlpha * juce::jmap(renderBloom, 0.42f, 0.62f)));
            g.drawLine(a.projected.x, a.projected.y, b.projected.x, b.projected.y, lineWidth);

            const auto cometProgress = (float) i / (float) juce::jmax(1, renderPointCount - 1);
            const auto cometStart = juce::jmap(lifeAmount, 0.82f, 0.58f);
            if (cometProgress > cometStart)
            {
                const auto cometStrength = std::pow((cometProgress - cometStart) / juce::jmax(0.08f, 1.0f - cometStart), 1.35f);
                const auto cometColour = softenColour(
                    a.colour.interpolatedWith(b.colour, 0.5f),
                    0.18f + 0.34f * renderBloom + 0.20f * cometStrength,
                    (0.035f + 0.28f * renderBloom + 0.44f * cometStrength) * (0.35f + 0.65f * renderBloom));
                g.setColour(cometColour);
                g.drawLine(a.projected.x, a.projected.y, b.projected.x, b.projected.y, (0.72f + 2.85f * cometStrength) * (0.42f + 0.76f * renderGlow + 0.72f * renderBloom));
            }
        }

        const auto head = trail.back();
        std::sort(trail.begin(), trail.end(), [](const TrailVertex& lhs, const TrailVertex& rhs) { return lhs.depth < rhs.depth; });
        for (const auto& vertex : trail)
        {
            if (vertex.halo > 0.10f)
            {
                const auto haloScale = 1.22f + 1.84f * vertex.halo + 0.92f * renderBloom;
                g.setColour(softenColour(vertex.colour, 0.14f + 0.20f * vertex.highlight, vertex.alpha * (0.010f + 0.14f * renderBloom + 0.14f * vertex.highlight)));
                g.fillEllipse(
                    vertex.projected.x - vertex.size * haloScale * 0.5f,
                    vertex.projected.y - vertex.size * haloScale * 0.5f,
                    vertex.size * haloScale,
                    vertex.size * haloScale);
            }

            g.setColour(vertex.colour);
            g.fillEllipse(vertex.projected.x - vertex.size * 0.5f, vertex.projected.y - vertex.size * 0.5f, vertex.size, vertex.size);

            if (vertex.highlight > 0.36f)
            {
                const auto glintSize = vertex.size * (0.18f + 0.22f * vertex.highlight);
                g.setColour(softenColour(vertex.colour, 0.72f, vertex.alpha * (0.12f + 0.28f * vertex.highlight)));
                g.fillEllipse(
                    vertex.projected.x - vertex.size * 0.16f,
                    vertex.projected.y - vertex.size * 0.28f,
                    glintSize,
                    glintSize);
            }
        }

        g.setColour(softenColour(head.colour, 0.34f + 0.34f * renderBloom, 0.025f + 0.20f * renderBloom));
        g.fillEllipse(head.projected.x - head.size * (1.34f + renderBloom), head.projected.y - head.size * (1.34f + renderBloom), head.size * (2.68f + 2.0f * renderBloom), head.size * (2.68f + 2.0f * renderBloom));
        g.setColour(head.colour.withAlpha(1.0f));
        g.fillEllipse(head.projected.x - head.size * 0.62f, head.projected.y - head.size * 0.62f, head.size * 1.24f, head.size * 1.24f);

        if (showCompassFrame)
        {
            const auto compassOrigin = sceneBounds.getTopRight().translated(-72.0f, 62.0f);
            const auto compassScale = 42.0f;
            auto projectDirection = [&](Vec3 point) {
                const auto rotatedX = point.x * cosYaw - point.z * sinYaw;
                const auto rotatedZ = point.x * sinYaw + point.z * cosYaw;
                const auto rotatedY = point.y * cosPitch - rotatedZ * sinPitch;
                const auto depth = point.y * sinPitch + rotatedZ * cosPitch;
                const auto perspective = 1.0f / (1.0f - depth * 0.16f);
                return juce::Point<float>(
                    compassOrigin.x + rotatedX * compassScale * perspective,
                    compassOrigin.y - rotatedY * compassScale * perspective);
            };

            auto drawCompassAxis = [&](Vec3 axis, const char* label, juce::Colour colour) {
                const auto end = projectDirection(axis);
                g.setColour(colour.withAlpha(0.62f));
                g.drawLine(compassOrigin.x, compassOrigin.y, end.x, end.y, 1.5f);
                g.setColour(softenColour(colour, 0.36f, 0.92f));
                g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
                g.drawText(label, juce::Rectangle<float>(end.x - 8.0f, end.y - 8.0f, 18.0f, 16.0f), juce::Justification::centred);
            };

            g.setColour(panelAlt.withAlpha(0.36f));
            g.fillEllipse(compassOrigin.x - 28.0f, compassOrigin.y - 28.0f, 56.0f, 56.0f);
            drawCompassAxis({ 1.0f, 0.0f, 0.0f }, "X", juce::Colour::fromRGB(239, 82, 92));
            drawCompassAxis({ 0.0f, 1.0f, 0.0f }, "Y", accent);
            drawCompassAxis({ 0.0f, 0.0f, 1.0f }, "Z", juce::Colour::fromRGB(94, 175, 255));
        }
    }
    g.setColour(muted.withAlpha(0.84f));
    g.setFont(juce::FontOptions(10.0f));
    if (frameMode == FrameMode::axes)
    {
        g.drawText("Axes: " + axisLabel(presets[(size_t) presetIndex].xLabel, "X") + " / "
                       + axisLabel(presets[(size_t) presetIndex].yLabel, "Y") + " / "
                       + axisLabel(presets[(size_t) presetIndex].zLabel, "Z"),
                   legend, juce::Justification::centredLeft);
    }
    else
    {
        const auto modeLabel = frameMode == FrameMode::ghost ? "Frame: Ghost Cube"
            : (frameMode == FrameMode::compass ? "Frame: Compass" : "Frame: Off");
        g.drawText(modeLabel, legend, juce::Justification::centredLeft);
    }
}

MetriqVisualizerPrototypeAudioProcessorEditor::MetriqVisualizerPrototypeAudioProcessorEditor(MetriqVisualizerPrototypeAudioProcessor& p)
    : AudioProcessorEditor(&p), pluginProcessor(p), tooltipWindow(this, 550)
{
    setResizable(true, true);
    setResizeLimits(minEditorWidth, minEditorHeight, maxEditorWidth, maxEditorHeight);
    setSize(defaultEditorWidth, defaultEditorHeight);

    auto setupLabel = [this](juce::Label& label, const char* textValue, float size = 11.0f) {
        label.setText(textValue, juce::dontSendNotification);
        label.setColour(juce::Label::textColourId, muted);
        label.setFont(juce::FontOptions(size));
        addAndMakeVisible(label);
    };

    auto setupSlider = [this](juce::Slider& slider, double min, double max, double interval, bool compactText = false) {
        slider.setRange(min, max, interval);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, compactText ? 38 : 44, compactText ? 14 : 16);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        addAndMakeVisible(slider);
    };

    auto describePair = [&](juce::Label& label, juce::Component& control, const juce::String& tooltip) {
        label.setTooltip(tooltip);
        if (auto* tooltipClient = dynamic_cast<juce::SettableTooltipClient*>(&control))
            tooltipClient->setTooltip(tooltip);
    };

    setupLabel(presetLabel, "Preset");

    for (int i = 0; i < (int) presets.size(); ++i)
        presetSelector.addItem(presets[(size_t) i].name, i + 1);
    presetSelector.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(presetSelector);

    advancedToggle.setButtonText("Advanced");
    advancedToggle.setColour(juce::ToggleButton::textColourId, text);
    advancedToggle.setTooltip("Show detailed analyzer, render, and manual X/Y/Z axis range controls.");
    advancedToggle.onClick = [this]() {
        updateAdvancedVisibility();
        resized();
    };
    addAndMakeVisible(advancedToggle);

    autoscaleButton.setButtonText("Autoscale XYZ");
    autoscaleButton.setTooltip("Scale X/Y/Z min and max to the mapped values observed so far. Let a representative passage play, then press this to fill the grid.");
    autoscaleButton.onClick = [this]() { autoscaleAxesToObservedBounds(); };
    addAndMakeVisible(autoscaleButton);

    forgetBoundsButton.setButtonText("Forget Bounds");
    forgetBoundsButton.setTooltip("Clear the remembered autoscale history. Use this after changing presets, normalization, or source material.");
    forgetBoundsButton.onClick = [this]() { forgetObservedAxisBounds(); };
    addAndMakeVisible(forgetBoundsButton);

    setupLabel(normalizeLabel, "Normalize");
    normalizeSelector.addItem("Z-Score", 1);
    normalizeSelector.addItem("Fixed", 2);
    normalizeSelector.addItem("Hybrid", 3);
    normalizeSelector.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(normalizeSelector);
    describePair(normalizeLabel, normalizeSelector, "Controls how analysis values are mapped into the grid. Z-Score adapts to recent audio, Fixed uses analytic ranges, and Hybrid blends both.");

    setupLabel(frameLabel, "Frame");
    frameSelector.addItem("Axes", 1);
    frameSelector.addItem("Ghost Cube", 2);
    frameSelector.addItem("Compass", 3);
    frameSelector.addItem("Off", 4);
    frameSelector.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(frameSelector);
    describePair(frameLabel, frameSelector, "Viewport reference mode. Axes shows the full grid, Ghost Cube keeps a subtle 3D frame, Compass shows a small orientation widget, and Off hides the frame.");

    setupLabel(zoomLabel, "Zoom");
    setupSlider(zoomSlider, 0.7, 2.2, 0.01);
    describePair(zoomLabel, zoomSlider, "Camera scale for the viewport. This zooms the scene without changing the underlying analysis values.");

    setupLabel(motionLabel, "Motion");
    setupSlider(motionSlider, 0.0, 1.0, 0.01);
    describePair(motionLabel, motionSlider, "Macro for organic movement: increases smoothing, curve continuity, and slew limiting.");
    setupLabel(lifeLabel, "Life");
    setupSlider(lifeSlider, 0.0, 1.0, 0.01);
    describePair(lifeLabel, lifeSlider, "Macro for trail persistence: controls how long older points remain visible and how comet-like the trace feels.");
    setupLabel(bloomLabel, "Bloom");
    setupSlider(bloomSlider, 0.0, 1.0, 0.01);
    describePair(bloomLabel, bloomSlider, "Macro for visual flare: increases halos, highlights, and line bloom. Low values stay intentionally restrained.");
    setupLabel(depthLabel, "Depth");
    setupSlider(depthSlider, 0.0, 1.0, 0.01);
    describePair(depthLabel, depthSlider, "Macro for perspective: changes camera spread, cube depth, and the strength of the 3D feeling.");
    setupLabel(reactivityLabel, "Reactivity");
    setupSlider(reactivitySlider, 0.0, 1.0, 0.01);
    describePair(reactivityLabel, reactivitySlider, "Macro for audio response: scales how strongly feature movement fills the X/Y/Z grid.");

    setupLabel(speedLabel, "Orbit");
    setupSlider(orbitSpeedSlider, 0.0, 1.5, 0.01);
    describePair(speedLabel, orbitSpeedSlider, "Automatic camera orbit speed. Set to zero for a static view.");

    setupLabel(fftLabel, "FFT");
    setupSlider(fftSizeSlider, (double) LiveFeatureExtractor::minFftOrder, (double) LiveFeatureExtractor::maxFftOrder, 1.0);
    describePair(fftLabel, fftSizeSlider, "Analyzer FFT size. Larger values improve frequency resolution but cost more CPU and respond more slowly.");
    fftSizeSlider.textFromValueFunction = [](double value) {
        return juce::String(1 << (int) std::lround(value));
    };
    fftSizeSlider.valueFromTextFunction = [](const juce::String& inputText) {
        const auto fftSize = juce::jlimit(1 << LiveFeatureExtractor::minFftOrder,
                                          1 << LiveFeatureExtractor::maxFftOrder,
                                          inputText.getIntValue());
        int order = LiveFeatureExtractor::minFftOrder;
        while ((1 << order) < fftSize && order < LiveFeatureExtractor::maxFftOrder)
            ++order;
        return (double) order;
    };

    setupLabel(curveLabel, "Curve");
    setupSlider(curveSlider, 0.0, 1.0, 0.01);
    describePair(curveLabel, curveSlider, "Render curve/detail amount. Higher values smooth and densify the trail; adaptive limits protect performance.");
    setupLabel(glowLabel, "Glow");
    setupSlider(traceGlowSlider, 0.1, 10.0, 0.01);
    describePair(glowLabel, traceGlowSlider, "Fine render glow amount for points and lines. Low values are cleaner and more analytic.");
    setupLabel(decayLabel, "Decay");
    setupSlider(traceDecaySlider, 0.1, 8.0, 0.01);
    describePair(decayLabel, traceDecaySlider, "Fine trail decay length. Higher values keep older nodes visible longer.");

    setupLabel(xMinLabel, "X min", 10.0f);
    setupLabel(xMaxLabel, "X max", 10.0f);
    setupLabel(yMinLabel, "Y min", 10.0f);
    setupLabel(yMaxLabel, "Y max", 10.0f);
    setupLabel(zMinLabel, "Z min", 10.0f);
    setupLabel(zMaxLabel, "Z max", 10.0f);
    setupSlider(xMinSlider, -6.0, 6.0, 0.1, true);
    setupSlider(xMaxSlider, -6.0, 6.0, 0.1, true);
    setupSlider(yMinSlider, -6.0, 6.0, 0.1, true);
    setupSlider(yMaxSlider, -6.0, 6.0, 0.1, true);
    setupSlider(zMinSlider, -6.0, 6.0, 0.1, true);
    setupSlider(zMaxSlider, -6.0, 6.0, 0.1, true);
    describePair(xMinLabel, xMinSlider, "Manual lower bound for the X axis. Use Autoscale first, then adjust by hand when needed.");
    describePair(xMaxLabel, xMaxSlider, "Manual upper bound for the X axis. Wider ranges make X motion smaller; narrower ranges fill more of the grid.");
    describePair(yMinLabel, yMinSlider, "Manual lower bound for the Y axis. Use Autoscale first, then adjust by hand when needed.");
    describePair(yMaxLabel, yMaxSlider, "Manual upper bound for the Y axis. Wider ranges make Y motion smaller; narrower ranges fill more of the grid.");
    describePair(zMinLabel, zMinSlider, "Manual lower bound for the Z axis. Use Autoscale first, then adjust by hand when needed.");
    describePair(zMaxLabel, zMaxSlider, "Manual upper bound for the Z axis. Wider ranges make Z motion smaller; narrower ranges fill more of the grid.");

    auto& state = pluginProcessor.getState();
    presetAttachment = std::make_unique<ComboBoxAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::preset, presetSelector);
    normalizeAttachment = std::make_unique<ComboBoxAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::normalizeMode, normalizeSelector);
    frameAttachment = std::make_unique<ComboBoxAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::frameMode, frameSelector);
    fftAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::fftOrder, fftSizeSlider);
    zoomAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zoom, zoomSlider);
    orbitSpeedAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::orbitSpeed, orbitSpeedSlider);
    curveAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::curve, curveSlider);
    glowAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::glow, traceGlowSlider);
    decayAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::decay, traceDecaySlider);
    motionAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::motion, motionSlider);
    lifeAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::life, lifeSlider);
    bloomAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::bloom, bloomSlider);
    depthAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::depth, depthSlider);
    reactivityAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::reactivity, reactivitySlider);
    xMinAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::xMin, xMinSlider);
    xMaxAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::xMax, xMaxSlider);
    yMinAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::yMin, yMinSlider);
    yMaxAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::yMax, yMaxSlider);
    zMinAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zMin, zMinSlider);
    zMaxAttachment = std::make_unique<SliderAttachment>(state, MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zMax, zMaxSlider);

    addAndMakeVisible(visualizer);
    updateAdvancedVisibility();
    updateDynamicTooltips();
    startTimerHz(24);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);

    juce::ColourGradient glow(accent.withAlpha(0.12f), 90.0f, 40.0f, juce::Colours::transparentBlack, 520.0f, 520.0f, true);
    g.setGradientFill(glow);
    g.fillEllipse(28.0f, 22.0f, 360.0f, 360.0f);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::updateAdvancedVisibility()
{
    const auto advanced = advancedToggle.getToggleState();
    std::array<juce::Component*, 22> advancedComponents {{
             &fftLabel, &fftSizeSlider, &speedLabel, &orbitSpeedSlider, &curveLabel, &curveSlider,
             &glowLabel, &traceGlowSlider, &decayLabel, &traceDecaySlider,
             &xMinLabel, &xMinSlider, &xMaxLabel, &xMaxSlider, &yMinLabel, &yMinSlider,
             &yMaxLabel, &yMaxSlider, &zMinLabel, &zMinSlider, &zMaxLabel, &zMaxSlider
    }};
    for (auto* component : advancedComponents)
        component->setVisible(advanced);

    autoscaleButton.setVisible(true);
    forgetBoundsButton.setVisible(true);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::updateDynamicTooltips()
{
    const auto presetIndex = (int) std::lround(parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::preset));
    const auto tooltip = presetTooltipText(presetIndex);
    presetLabel.setTooltip(tooltip);
    presetSelector.setTooltip(tooltip);
}

float MetriqVisualizerPrototypeAudioProcessorEditor::parameterValue(const juce::String& parameterId) const
{
    if (auto* parameter = pluginProcessor.getState().getRawParameterValue(parameterId))
        return parameter->load();
    return 0.0f;
}

void MetriqVisualizerPrototypeAudioProcessorEditor::setParameterValue(const juce::String& parameterId, float value)
{
    if (auto* parameter = pluginProcessor.getState().getParameter(parameterId))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    }
}

void MetriqVisualizerPrototypeAudioProcessorEditor::autoscaleAxesToObservedBounds()
{
    const auto bounds = visualizer.getObservedAxisBounds();
    if (! bounds.valid)
        return;

    setParameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::xMin, paddedAxisLow(bounds.xMin, bounds.xMax));
    setParameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::xMax, paddedAxisHigh(bounds.xMin, bounds.xMax));
    setParameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::yMin, paddedAxisLow(bounds.yMin, bounds.yMax));
    setParameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::yMax, paddedAxisHigh(bounds.yMin, bounds.yMax));
    setParameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zMin, paddedAxisLow(bounds.zMin, bounds.zMax));
    setParameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zMax, paddedAxisHigh(bounds.zMin, bounds.zMax));
}

void MetriqVisualizerPrototypeAudioProcessorEditor::forgetObservedAxisBounds()
{
    visualizer.forgetObservedAxisBounds();
}

void MetriqVisualizerPrototypeAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(18);
    const auto advanced = advancedToggle.getToggleState();
    const auto compactControls = bounds.getWidth() < 860;

    auto placePair = [](juce::Rectangle<int>& row, juce::Label& label, juce::Component& control, int labelWidth, int controlWidth) {
        label.setBounds(row.removeFromLeft(labelWidth));
        control.setBounds(row.removeFromLeft(controlWidth));
        row.removeFromLeft(8);
    };

    auto top = bounds.removeFromTop(compactControls ? 96 : 62);
    auto topRow = top.removeFromTop(28);
    advancedToggle.setBounds(topRow.removeFromRight(104));
    topRow.removeFromRight(8);
    if (! compactControls)
    {
        forgetBoundsButton.setBounds(topRow.removeFromRight(112));
        topRow.removeFromRight(8);
        autoscaleButton.setBounds(topRow.removeFromRight(116));
        topRow.removeFromRight(12);
    }
    placePair(topRow, presetLabel, presetSelector, 42, juce::jmax(180, topRow.getWidth()));

    top.removeFromTop(6);
    auto secondRow = top.removeFromTop(28);
    if (compactControls)
    {
        forgetBoundsButton.setBounds(secondRow.removeFromRight((secondRow.getWidth() - 8) / 2));
        secondRow.removeFromRight(8);
        autoscaleButton.setBounds(secondRow.removeFromRight(secondRow.getWidth()));
        top.removeFromTop(6);
        auto thirdRow = top.removeFromTop(28);
        placePair(thirdRow, normalizeLabel, normalizeSelector, 58, 104);
        placePair(thirdRow, frameLabel, frameSelector, 42, 108);
        placePair(thirdRow, zoomLabel, zoomSlider, 34, juce::jmax(120, thirdRow.getWidth()));
    }
    else
    {
        placePair(secondRow, normalizeLabel, normalizeSelector, 58, 128);
        placePair(secondRow, frameLabel, frameSelector, 42, 138);
        placePair(secondRow, zoomLabel, zoomSlider, 34, juce::jmax(180, secondRow.getWidth()));
    }

    bounds.removeFromTop(8);

    auto macroRow = bounds.removeFromTop(compactControls ? 116 : 56);
    auto placeMacro = [&](juce::Rectangle<int>& row, juce::Label& label, juce::Slider& slider, int width) {
        auto cell = row.removeFromLeft(width);
        label.setBounds(cell.removeFromTop(18));
        slider.setBounds(cell);
        row.removeFromLeft(10);
    };

    if (compactControls)
    {
        auto rowA = macroRow.removeFromTop(54);
        auto cellWidth = (rowA.getWidth() - 20) / 3;
        placeMacro(rowA, motionLabel, motionSlider, cellWidth);
        placeMacro(rowA, lifeLabel, lifeSlider, cellWidth);
        placeMacro(rowA, bloomLabel, bloomSlider, cellWidth);
        macroRow.removeFromTop(8);
        auto rowB = macroRow;
        cellWidth = (rowB.getWidth() - 10) / 2;
        placeMacro(rowB, depthLabel, depthSlider, cellWidth);
        placeMacro(rowB, reactivityLabel, reactivitySlider, cellWidth);
    }
    else
    {
        auto cellWidth = (macroRow.getWidth() - 40) / 5;
        placeMacro(macroRow, motionLabel, motionSlider, cellWidth);
        placeMacro(macroRow, lifeLabel, lifeSlider, cellWidth);
        placeMacro(macroRow, bloomLabel, bloomSlider, cellWidth);
        placeMacro(macroRow, depthLabel, depthSlider, cellWidth);
        placeMacro(macroRow, reactivityLabel, reactivitySlider, cellWidth);
    }

    bounds.removeFromTop(8);
    if (advanced)
    {
        auto advancedRow = bounds.removeFromTop(compactControls ? 84 : 56);
        if (compactControls)
        {
            auto rowA = advancedRow.removeFromTop(26);
            placePair(rowA, fftLabel, fftSizeSlider, 28, 136);
            placePair(rowA, speedLabel, orbitSpeedSlider, 36, juce::jmax(120, rowA.getWidth()));
            advancedRow.removeFromTop(6);
            auto rowB = advancedRow.removeFromTop(26);
            placePair(rowB, curveLabel, curveSlider, 38, 134);
            placePair(rowB, glowLabel, traceGlowSlider, 36, 134);
            placePair(rowB, decayLabel, traceDecaySlider, 42, juce::jmax(120, rowB.getWidth()));
        }
        else
        {
            auto rowA = advancedRow.removeFromTop(26);
            placePair(rowA, fftLabel, fftSizeSlider, 28, 136);
            placePair(rowA, speedLabel, orbitSpeedSlider, 36, 132);
            placePair(rowA, curveLabel, curveSlider, 38, 132);
            placePair(rowA, glowLabel, traceGlowSlider, 36, 132);
            placePair(rowA, decayLabel, traceDecaySlider, 42, 132);
        }

        bounds.removeFromTop(6);
        auto axesRow = bounds.removeFromTop(50);
        auto placeAxisControl = [&](juce::Rectangle<int>& row, juce::Label& label, juce::Slider& slider, int width) {
            auto cell = row.removeFromLeft(width);
            label.setBounds(cell.removeFromTop(16));
            slider.setBounds(cell);
            row.removeFromLeft(8);
        };

        const auto axisWidth = compactControls ? (axesRow.getWidth() - 16) / 3 : (axesRow.getWidth() - 40) / 6;
        if (compactControls)
        {
            auto rowA = axesRow.removeFromTop(24);
            placeAxisControl(rowA, xMinLabel, xMinSlider, axisWidth);
            placeAxisControl(rowA, xMaxLabel, xMaxSlider, axisWidth);
            placeAxisControl(rowA, yMinLabel, yMinSlider, axisWidth);
            auto rowB = axesRow;
            placeAxisControl(rowB, yMaxLabel, yMaxSlider, axisWidth);
            placeAxisControl(rowB, zMinLabel, zMinSlider, axisWidth);
            placeAxisControl(rowB, zMaxLabel, zMaxSlider, axisWidth);
        }
        else
        {
            placeAxisControl(axesRow, xMinLabel, xMinSlider, axisWidth);
            placeAxisControl(axesRow, xMaxLabel, xMaxSlider, axisWidth);
            placeAxisControl(axesRow, yMinLabel, yMinSlider, axisWidth);
            placeAxisControl(axesRow, yMaxLabel, yMaxSlider, axisWidth);
            placeAxisControl(axesRow, zMinLabel, zMinSlider, axisWidth);
            placeAxisControl(axesRow, zMaxLabel, zMaxSlider, axisWidth);
        }
        bounds.removeFromTop(10);
    }

    visualizer.setBounds(bounds);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::timerCallback()
{
    pluginProcessor.updateAnalyzer();
    updateDynamicTooltips();
    const auto fftOrder = (int) std::lround(parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::fftOrder));
    if (fftOrder != pluginProcessor.getAnalyzerFftOrder())
        pluginProcessor.setAnalyzerFftOrder(fftOrder);

    orbitAngle += parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::orbitSpeed) * 0.015f;
    const auto normalizeIndex = (int) std::lround(parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::normalizeMode));
    const auto frameModeIndex = (int) std::lround(parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::frameMode));
    visualizer.setSnapshot(
        pluginProcessor.getAnalyzerSnapshot(),
        (int) std::lround(parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::preset)),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zoom),
        orbitAngle,
        normalizeIndex == 0
            ? VisualizerPanel::NormalizeMode::zscore
            : (normalizeIndex == 1
                ? VisualizerPanel::NormalizeMode::fixed
                : VisualizerPanel::NormalizeMode::hybrid),
        frameModeIndex == 0
            ? VisualizerPanel::FrameMode::axes
            : (frameModeIndex == 1
                ? VisualizerPanel::FrameMode::ghost
                : (frameModeIndex == 2
                    ? VisualizerPanel::FrameMode::compass
                    : VisualizerPanel::FrameMode::off)),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::curve),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::glow),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::decay),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::motion),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::life),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::bloom),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::depth),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::reactivity),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::xMin),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::xMax),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::yMin),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::yMax),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zMin),
        parameterValue(MetriqVisualizerPrototypeAudioProcessor::ParameterIds::zMax));
}
