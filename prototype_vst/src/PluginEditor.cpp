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
constexpr int defaultEditorWidth = 820;
constexpr int defaultEditorHeight = 900;
constexpr int minEditorWidth = 700;
constexpr int minEditorHeight = 720;
constexpr int maxEditorWidth = 1280;
constexpr int maxEditorHeight = 1200;
constexpr int maxRenderedTrailPoints = 220;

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

constexpr std::array<VisualPreset, 4> presets {{
    { "Pitch / Timbre / Motion", "Pitch class", "Timbre", "Motion", "Brightness", "Loudness", -3.0f, 3.0f },
    { "Rhythm / Brightness / Texture", "Rhythm", "Brightness", "Texture", "Dominant Hz", "Energy / noise", -3.0f, 3.0f },
    { "Audio PCA-ish", "MFCC 1", "MFCC 2", "Entropy", "Pitch", "Attack", -3.0f, 3.0f },
    { "Spectral Orbit", "Pitch", "Contrast", "Bandwidth", "Flux", "Presence", -3.0f, 3.0f },
}};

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
};

struct Vec3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

float percentileOf(std::vector<float> values, float percentile)
{
    if (values.empty())
        return 0.0f;

    percentile = juce::jlimit(0.0f, 100.0f, percentile);
    const auto index = (size_t) juce::jlimit(0, (int) values.size() - 1, (int) std::round((percentile * 0.01f) * (float) (values.size() - 1)));
    std::nth_element(values.begin(), values.begin() + (long) index, values.end());
    return values[index];
}

float robustNormalizeValue(const std::vector<float>& values, float value)
{
    if (values.empty())
        return 0.5f;

    auto sample = values;
    auto low = percentileOf(sample, 2.0f);
    auto high = percentileOf(sample, 98.0f);

    if (std::abs(high - low) < 1.0e-6f)
    {
        auto minmax = std::minmax_element(values.begin(), values.end());
        low = *minmax.first;
        high = *minmax.second;
    }

    if (std::abs(high - low) < 1.0e-6f)
        return 0.5f;

    return juce::jlimit(0.0f, 1.0f, (value - low) / (high - low));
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

juce::Colour plasmaColour(float value, float alpha)
{
    struct ColourStop { float position; juce::Colour colour; };
    static const std::array<ColourStop, 6> stops {{
        { 0.00f, juce::Colour::fromRGB(13, 8, 135) },
        { 0.20f, juce::Colour::fromRGB(84, 3, 160) },
        { 0.40f, juce::Colour::fromRGB(139, 10, 165) },
        { 0.62f, juce::Colour::fromRGB(193, 56, 132) },
        { 0.82f, juce::Colour::fromRGB(241, 135, 97) },
        { 1.00f, juce::Colour::fromRGB(240, 249, 33) },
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
}

void VisualizerPanel::setSnapshot(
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
    float nextAxisMaxZ)
{
    snapshot = nextSnapshot;
    presetIndex = juce::jlimit(0, (int) presets.size() - 1, nextPresetIndex);
    zoom = juce::jlimit(0.55f, 2.5f, nextZoom);
    orbitAngle = nextOrbitAngle;
    normalizeMode = nextNormalizeMode;
    traceGlowSize = juce::jlimit(0.1f, 10.0f, nextTraceGlowSize);
    traceDecayLength = juce::jlimit(0.1f, 8.0f, nextTraceDecayLength);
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

void VisualizerPanel::drawScene(juce::Graphics& g, juce::Rectangle<float> bounds) const
{
    g.setColour(panelAlt);
    g.fillRoundedRectangle(bounds, 14.0f);
    g.setColour(outline.withAlpha(0.55f));
    g.drawRoundedRectangle(bounds, 14.0f, 1.0f);

    const auto valid = snapshot.validHistoryPoints;
    if (valid <= 1)
        return;

    auto legend = bounds.removeFromBottom(18.0f);
    auto sceneBounds = bounds.reduced(6.0f, 6.0f);

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(sceneBounds.getSmallestIntegerContainer());

        const auto rmsSmooth = movingAverageHistory(snapshot.rmsHistory, valid, 5);
        const auto centroidSmooth = movingAverageHistory(snapshot.centroidHistory, valid, 7);
        const auto bandwidthSmooth = movingAverageHistory(snapshot.bandwidthHistory, valid, 7);
        const auto rolloffSmooth = movingAverageHistory(snapshot.rolloffHistory, valid, 7);
        const auto flatnessSmooth = movingAverageHistory(snapshot.flatnessHistory, valid, 5);
        const auto fluxSmooth = movingAverageHistory(snapshot.fluxHistory, valid, 7);
        const auto onsetSmooth = movingAverageHistory(snapshot.onsetHistory, valid, 7);
        const auto dominantSmooth = movingAverageHistory(snapshot.dominantHzHistory, valid, 9);
        const auto pitchSmooth = movingAverageHistory(snapshot.pitchHzHistory, valid, 11);
        const auto chromaMeanSmooth = movingAverageHistory(snapshot.chromaMeanHistory, valid, 7);
        const auto chromaEntropySmooth = movingAverageHistory(snapshot.chromaEntropyHistory, valid, 7);
        const auto contrastSmooth = movingAverageHistory(snapshot.contrastHistory, valid, 7);
        const auto mfcc1Smooth = movingAverageHistory(snapshot.mfcc1History, valid, 5);
        const auto mfcc2Smooth = movingAverageHistory(snapshot.mfcc2History, valid, 5);

        const auto rmsZ = clipToRange(zscoreHistory(rmsSmooth, valid), valid, -3.0f, 3.0f);
        const auto centroidZ = clipToRange(zscoreHistory(centroidSmooth, valid), valid, -3.0f, 3.0f);
        const auto bandwidthZ = clipToRange(zscoreHistory(bandwidthSmooth, valid), valid, -3.0f, 3.0f);
        const auto rolloffZ = clipToRange(zscoreHistory(rolloffSmooth, valid), valid, -3.0f, 3.0f);
        const auto flatnessZ = clipToRange(zscoreHistory(flatnessSmooth, valid), valid, -3.0f, 3.0f);
        const auto fluxZ = clipToRange(zscoreHistory(fluxSmooth, valid), valid, -3.0f, 3.0f);
        const auto onsetZ = clipToRange(zscoreHistory(onsetSmooth, valid), valid, -3.0f, 3.0f);
        const auto dominantZ = clipToRange(zscoreHistory(dominantSmooth, valid), valid, -3.0f, 3.0f);
        const auto pitchZ = clipToRange(zscoreHistory(pitchSmooth, valid), valid, -3.0f, 3.0f);
        const auto chromaMeanZ = clipToRange(zscoreHistory(chromaMeanSmooth, valid), valid, -3.0f, 3.0f);
        const auto chromaEntropyZ = clipToRange(zscoreHistory(chromaEntropySmooth, valid), valid, -3.0f, 3.0f);
        const auto contrastZ = clipToRange(zscoreHistory(contrastSmooth, valid), valid, -3.0f, 3.0f);
        const auto mfcc1Z = clipToRange(zscoreHistory(mfcc1Smooth, valid), valid, -3.0f, 3.0f);
        const auto mfcc2Z = clipToRange(zscoreHistory(mfcc2Smooth, valid), valid, -3.0f, 3.0f);
        const auto centroidFixed = mapLogHzRange(centroidSmooth, valid, 80.0f, std::max(6000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto bandwidthFixed = mapLogHzRange(bandwidthSmooth, valid, 80.0f, std::max(8000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto rolloffFixed = mapLogHzRange(rolloffSmooth, valid, 120.0f, std::max(10000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto flatnessFixed = mapLinearRange(flatnessSmooth, valid, 0.0f, 1.0f, -3.0f, 3.0f);
        const auto fluxFixed = mapLinearRange(fluxSmooth, valid, 0.0f, 0.8f, -3.0f, 3.0f);
        const auto onsetFixed = mapLinearRange(onsetSmooth, valid, 0.0f, 6.0f, -3.0f, 3.0f);
        const auto dominantFixed = mapLogHzRange(dominantSmooth, valid, 80.0f, std::max(6000.0f, (float) snapshot.sampleRate * 0.5f), -3.0f, 3.0f);
        const auto pitchFixed = mapLogHzRange(pitchSmooth, valid, 50.0f, 2000.0f, -3.0f, 3.0f);
        const auto chromaMeanFixed = mapLog1pRange(chromaMeanSmooth, valid, 8.0f, -3.0f, 3.0f);
        const auto chromaEntropyFixed = mapLinearRange(chromaEntropySmooth, valid, 0.0f, 3.6f, -3.0f, 3.0f);
        const auto contrastFixed = mapLinearRange(contrastSmooth, valid, 0.0f, 2.8f, -3.0f, 3.0f);
        const auto mfcc1Fixed = mapLinearRange(mfcc1Smooth, valid, -80.0f, 80.0f, -3.0f, 3.0f);
        const auto mfcc2Fixed = mapLinearRange(mfcc2Smooth, valid, -80.0f, 80.0f, -3.0f, 3.0f);
        const auto activeMask = computeLowSignalMask(rmsSmooth, valid, 24.0f);

        const auto traceWindowCount = juce::jmin(valid, maxRenderedTrailPoints);
        const auto traceStart = juce::jmax(0, valid - traceWindowCount);

        const auto center = sceneBounds.getCentre();
        const auto sceneRadius = std::min(sceneBounds.getWidth(), sceneBounds.getHeight()) * 0.31f * zoom;
        const auto yaw = orbitAngle;
        const auto pitchAngle = 0.34f;
        const auto cosYaw = std::cos(yaw);
        const auto sinYaw = std::sin(yaw);
        const auto cosPitch = std::cos(pitchAngle);
        const auto sinPitch = std::sin(pitchAngle);
        const auto cameraDistance = 4.4f;
        const auto cubeScale = 2.2f;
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
        std::vector<float> sizeSeries((size_t) traceCount);

        for (int tracePos = 0; tracePos < traceCount; ++tracePos)
        {
            const auto i = traceIndices[(size_t) tracePos];
            float x = 0.0f;
            float y = 0.0f;
            float z = 0.0f;
            float colorValue = 0.5f;
            float sizeValue = 0.5f;

            switch (presetIndex)
            {
                case 0:
                    x = blendModeValue(normalizeMode,
                                       0.7f * chromaMeanZ[(size_t) i] + 0.3f * pitchZ[(size_t) i],
                                       0.7f * chromaMeanFixed[(size_t) i] + 0.3f * pitchFixed[(size_t) i]);
                    y = blendModeValue(normalizeMode,
                                       0.6f * mfcc1Z[(size_t) i] + 0.4f * mfcc2Z[(size_t) i],
                                       0.6f * mfcc1Fixed[(size_t) i] + 0.4f * mfcc2Fixed[(size_t) i]);
                    z = blendModeValue(normalizeMode,
                                       0.6f * fluxZ[(size_t) i] + 0.4f * onsetZ[(size_t) i],
                                       0.6f * fluxFixed[(size_t) i] + 0.4f * onsetFixed[(size_t) i]);
                    colorValue = blendDisplayValue(normalizeMode, centroidZ[(size_t) i], centroidFixed[(size_t) i]);
                    sizeValue = blendDisplayValue(normalizeMode, std::abs(rmsZ[(size_t) i]), rmsSmooth[(size_t) i]);
                    break;
                case 1:
                    x = blendModeValue(normalizeMode,
                                       0.7f * onsetZ[(size_t) i] + 0.3f * fluxZ[(size_t) i],
                                       0.7f * onsetFixed[(size_t) i] + 0.3f * fluxFixed[(size_t) i]);
                    y = blendModeValue(normalizeMode, centroidZ[(size_t) i], centroidFixed[(size_t) i]);
                    z = blendModeValue(normalizeMode,
                                       0.6f * flatnessZ[(size_t) i] + 0.4f * contrastZ[(size_t) i],
                                       0.6f * flatnessFixed[(size_t) i] + 0.4f * contrastFixed[(size_t) i]);
                    colorValue = blendDisplayValue(normalizeMode, dominantZ[(size_t) i], dominantFixed[(size_t) i]);
                    sizeValue = blendDisplayValue(normalizeMode, std::abs(rmsZ[(size_t) i]), rmsSmooth[(size_t) i]);
                    break;
                case 2:
                    x = blendModeValue(normalizeMode, mfcc1Z[(size_t) i], mfcc1Fixed[(size_t) i]);
                    y = blendModeValue(normalizeMode, mfcc2Z[(size_t) i], mfcc2Fixed[(size_t) i]);
                    z = blendModeValue(normalizeMode,
                                       0.65f * chromaEntropyZ[(size_t) i] - 0.35f * flatnessZ[(size_t) i],
                                       0.65f * chromaEntropyFixed[(size_t) i] - 0.35f * flatnessFixed[(size_t) i]);
                    colorValue = blendDisplayValue(normalizeMode, pitchZ[(size_t) i], pitchFixed[(size_t) i]);
                    sizeValue = blendDisplayValue(normalizeMode, std::abs(onsetZ[(size_t) i]), onsetSmooth[(size_t) i]);
                    break;
                default:
                    x = blendModeValue(normalizeMode,
                                       0.7f * pitchZ[(size_t) i] + 0.3f * chromaMeanZ[(size_t) i],
                                       0.7f * pitchFixed[(size_t) i] + 0.3f * chromaMeanFixed[(size_t) i]);
                    y = blendModeValue(normalizeMode,
                                       0.6f * contrastZ[(size_t) i] + 0.4f * mfcc1Z[(size_t) i],
                                       0.6f * contrastFixed[(size_t) i] + 0.4f * mfcc1Fixed[(size_t) i]);
                    z = blendModeValue(normalizeMode,
                                       0.65f * bandwidthZ[(size_t) i] + 0.35f * rolloffZ[(size_t) i],
                                       0.65f * bandwidthFixed[(size_t) i] + 0.35f * rolloffFixed[(size_t) i]);
                    colorValue = blendDisplayValue(normalizeMode, fluxZ[(size_t) i], fluxFixed[(size_t) i]);
                    sizeValue = blendDisplayValue(normalizeMode, std::abs(flatnessZ[(size_t) i]), flatnessSmooth[(size_t) i]);
                    break;
            }

            xSeries[(size_t) tracePos] = x;
            ySeries[(size_t) tracePos] = y;
            zSeries[(size_t) tracePos] = z;
            colorSeries[(size_t) tracePos] = colorValue;
            sizeSeries[(size_t) tracePos] = sizeValue;
        }

        if (traceCount > 2)
        {
            movingAverageInPlace(xSeries, 5);
            movingAverageInPlace(ySeries, 5);
            movingAverageInPlace(zSeries, 5);
            movingAverageInPlace(colorSeries, 3);
            movingAverageInPlace(sizeSeries, 3);

            applySlewLimit(xSeries, 0.34f);
            applySlewLimit(ySeries, 0.34f);
            applySlewLimit(zSeries, 0.34f);
        }

        std::vector<TrailVertex> trail;
        trail.reserve((size_t) traceCount);

        auto makePoint = [&](int traceIndex) {
            const auto localIndex = (size_t) traceIndex;
            auto projectedPoint = projectCubePoint({
                remapToUnit(xSeries[localIndex], axisMinX, axisMaxX),
                remapToUnit(ySeries[localIndex], axisMinY, axisMaxY),
                remapToUnit(zSeries[localIndex], axisMinZ, axisMaxZ)
            });

            const auto decayFrac = (float) traceIndex / ((float) juce::jmax(1, traceCount - 1) * traceDecayLength);
            const auto fade01 = std::pow(juce::jlimit(0.0f, 1.0f, decayFrac), 1.35f);
            const auto alpha = juce::jlimit(0.05f, 0.82f, 0.82f * fade01);
            const auto sizeNorm = robustNormalizeValue(sizeSeries, sizeSeries[localIndex]);
            const auto colourNorm = robustNormalizeValue(colorSeries, colorSeries[localIndex]);
            const auto pointSize = juce::jmap(sizeNorm, 0.0f, 1.0f, 1.4f, 4.6f) * (0.52f + 0.98f * std::sqrt(fade01)) * (0.7f + 0.7f * traceGlowSize);

            return TrailVertex {
                projectedPoint.projected,
                projectedPoint.depth,
                pointSize * projectedPoint.size,
                plasmaColour(colourNorm, alpha),
                alpha
            };
        };

        for (int traceIndex = 0; traceIndex < traceCount; ++traceIndex)
            trail.push_back(makePoint(traceIndex));

        const std::array<std::pair<int, int>, 12> cubeEdges {{
            { 0, 1 }, { 0, 2 }, { 0, 4 }, { 1, 3 }, { 1, 5 }, { 2, 3 },
            { 2, 6 }, { 3, 7 }, { 4, 5 }, { 4, 6 }, { 5, 7 }, { 6, 7 }
        }};
        const std::array<Vec3, 8> cubeCorners {{
            { 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f },
            { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 1.0f }, { 1.0f, 1.0f, 1.0f }
        }};

        const auto paneFill = juce::Colour::fromRGBA(15, 22, 31, 30);
        const auto paneEdge = juce::Colour::fromRGBA(179, 194, 214, 32);
        const std::array<std::array<int, 4>, 3> paneFaces {{
            { 0, 1, 3, 2 }, { 0, 2, 6, 4 }, { 0, 1, 5, 4 }
        }};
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
            g.strokePath(pane, juce::PathStrokeType(0.8f));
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

        drawPlaneGrid({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, axisMinX, axisMaxX, axisMinY, axisMaxY);
        drawPlaneGrid({ 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, axisMinY, axisMaxY, axisMinZ, axisMaxZ);
        drawPlaneGrid({ 0.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }, axisMinX, axisMaxX, axisMinZ, axisMaxZ);

        g.setColour(outline.withAlpha(0.24f));
        for (const auto& edge : cubeEdges)
        {
            const auto a = projectCubePoint(cubeCorners[(size_t) edge.first]).projected;
            const auto b = projectCubePoint(cubeCorners[(size_t) edge.second]).projected;
            g.drawLine(a.x, a.y, b.x, b.y, 1.0f);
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

        drawAxis({ 1.0f, 0.0f, 0.0f }, presets[(size_t) presetIndex].xLabel, accent, axisMinX, axisMaxX);
        drawAxis({ 0.0f, 1.0f, 0.0f }, presets[(size_t) presetIndex].yLabel, juce::Colour::fromRGB(94, 175, 255), axisMinY, axisMaxY);
        drawAxis({ 0.0f, 0.0f, 1.0f }, presets[(size_t) presetIndex].zLabel, warning, axisMinZ, axisMaxZ);

        for (int i = 1; i < traceCount; ++i)
        {
            const auto& a = trail[(size_t) (i - 1)];
            const auto& b = trail[(size_t) i];
            const auto lineAlpha = juce::jmin(a.alpha, b.alpha);
            const auto lineWidth = juce::jmap((a.size + b.size) * 0.5f, 1.4f, 4.6f, 0.75f, 1.45f) * (0.65f + 0.75f * traceGlowSize);
            g.setColour(a.colour.interpolatedWith(b.colour, 0.5f).withAlpha(lineAlpha * 0.58f));
            g.drawLine(a.projected.x, a.projected.y, b.projected.x, b.projected.y, lineWidth);

            const auto cometProgress = (float) i / (float) juce::jmax(1, traceCount - 1);
            if (cometProgress > 0.72f)
            {
                const auto cometStrength = std::pow((cometProgress - 0.72f) / 0.28f, 1.35f);
                const auto cometColour = softenColour(
                    a.colour.interpolatedWith(b.colour, 0.5f),
                    0.28f + 0.34f * cometStrength,
                    0.18f + 0.72f * cometStrength);
                g.setColour(cometColour);
                g.drawLine(a.projected.x, a.projected.y, b.projected.x, b.projected.y, (1.1f + 2.8f * cometStrength) * (0.65f + 0.95f * traceGlowSize));
            }
        }

        const auto head = trail.back();
        std::sort(trail.begin(), trail.end(), [](const TrailVertex& lhs, const TrailVertex& rhs) { return lhs.depth < rhs.depth; });
        for (const auto& vertex : trail)
        {
            g.setColour(vertex.colour);
            g.fillEllipse(vertex.projected.x - vertex.size * 0.5f, vertex.projected.y - vertex.size * 0.5f, vertex.size, vertex.size);
        }

        g.setColour(head.colour.withAlpha(1.0f));
        g.fillEllipse(head.projected.x - head.size * 0.62f, head.projected.y - head.size * 0.62f, head.size * 1.24f, head.size * 1.24f);
    }
    g.setColour(muted.withAlpha(0.84f));
    g.setFont(juce::FontOptions(10.0f));
    g.drawText("Axes: " + juce::String(presets[(size_t) presetIndex].xLabel) + " / "
                   + juce::String(presets[(size_t) presetIndex].yLabel) + " / "
                   + juce::String(presets[(size_t) presetIndex].zLabel),
               legend, juce::Justification::centredLeft);
}

MetriqVisualizerPrototypeAudioProcessorEditor::MetriqVisualizerPrototypeAudioProcessorEditor(MetriqVisualizerPrototypeAudioProcessor& p)
    : AudioProcessorEditor(&p), pluginProcessor(p)
{
    setResizable(true, true);
    setResizeLimits(minEditorWidth, minEditorHeight, maxEditorWidth, maxEditorHeight);
    setSize(defaultEditorWidth, defaultEditorHeight);

    titleLabel.setText("", juce::dontSendNotification);
    titleLabel.setColour(juce::Label::textColourId, text);
    titleLabel.setFont(juce::FontOptions(1.0f));

    subtitleLabel.setText("", juce::dontSendNotification);
    subtitleLabel.setColour(juce::Label::textColourId, muted);
    subtitleLabel.setFont(juce::FontOptions(1.0f));

    presetLabel.setText("Preset", juce::dontSendNotification);
    presetLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(presetLabel);
    presetLabel.setFont(juce::FontOptions(11.0f));

    for (int i = 0; i < (int) presets.size(); ++i)
        presetSelector.addItem(presets[(size_t) i].name, i + 1);
    presetSelector.setSelectedId(1);
    presetSelector.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(presetSelector);

    normalizeLabel.setText("Normalize", juce::dontSendNotification);
    normalizeLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(normalizeLabel);
    normalizeLabel.setFont(juce::FontOptions(11.0f));

    normalizeSelector.addItem("Z-Score", 1);
    normalizeSelector.addItem("Fixed", 2);
    normalizeSelector.addItem("Hybrid", 3);
    normalizeSelector.setSelectedId(3);
    normalizeSelector.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(normalizeSelector);

    zoomLabel.setText("Zoom", juce::dontSendNotification);
    zoomLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(zoomLabel);
    zoomLabel.setFont(juce::FontOptions(11.0f));

    zoomSlider.setRange(0.7, 2.2, 0.01);
    zoomSlider.setValue(1.0);
    zoomSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 16);
    zoomSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    addAndMakeVisible(zoomSlider);

    speedLabel.setText("Orbit Speed", juce::dontSendNotification);
    speedLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(speedLabel);
    speedLabel.setFont(juce::FontOptions(11.0f));

    orbitSpeedSlider.setRange(0.0, 1.5, 0.01);
    orbitSpeedSlider.setValue(0.6);
    orbitSpeedSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 16);
    orbitSpeedSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    addAndMakeVisible(orbitSpeedSlider);

    glowLabel.setText("Glow", juce::dontSendNotification);
    glowLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(glowLabel);
    glowLabel.setFont(juce::FontOptions(11.0f));

    traceGlowSlider.setRange(0.1, 10.0, 0.01);
    traceGlowSlider.setValue(1.0);
    traceGlowSlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 16);
    traceGlowSlider.setSliderStyle(juce::Slider::LinearHorizontal);
    addAndMakeVisible(traceGlowSlider);

    decayLabel.setText("Decay Length", juce::dontSendNotification);
    decayLabel.setColour(juce::Label::textColourId, muted);
    addAndMakeVisible(decayLabel);
    decayLabel.setFont(juce::FontOptions(11.0f));

    traceDecaySlider.setRange(0.1, 8.0, 0.01);
    traceDecaySlider.setValue(1.0);
    traceDecaySlider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 42, 16);
    traceDecaySlider.setSliderStyle(juce::Slider::LinearHorizontal);
    addAndMakeVisible(traceDecaySlider);

    auto setupAxisLabel = [this](juce::Label& label, const char* textValue) {
        label.setText(textValue, juce::dontSendNotification);
        label.setColour(juce::Label::textColourId, muted);
        label.setFont(juce::FontOptions(10.0f));
        addAndMakeVisible(label);
    };
    setupAxisLabel(xMinLabel, "X min");
    setupAxisLabel(xMaxLabel, "X max");
    setupAxisLabel(yMinLabel, "Y min");
    setupAxisLabel(yMaxLabel, "Y max");
    setupAxisLabel(zMinLabel, "Z min");
    setupAxisLabel(zMaxLabel, "Z max");

    auto setupAxisSlider = [this](juce::Slider& slider, double value) {
        slider.setRange(-6.0, 6.0, 0.1);
        slider.setValue(value);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 38, 14);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        addAndMakeVisible(slider);
    };
    setupAxisSlider(xMinSlider, presets[0].axisMin);
    setupAxisSlider(xMaxSlider, presets[0].axisMax);
    setupAxisSlider(yMinSlider, presets[0].axisMin);
    setupAxisSlider(yMaxSlider, presets[0].axisMax);
    setupAxisSlider(zMinSlider, presets[0].axisMin);
    setupAxisSlider(zMaxSlider, presets[0].axisMax);

    presetSelector.onChange = [this]() {
        const auto index = juce::jlimit(0, (int) presets.size() - 1, presetSelector.getSelectedItemIndex());
        const auto& preset = presets[(size_t) index];
        xMinSlider.setValue(preset.axisMin, juce::dontSendNotification);
        xMaxSlider.setValue(preset.axisMax, juce::dontSendNotification);
        yMinSlider.setValue(preset.axisMin, juce::dontSendNotification);
        yMaxSlider.setValue(preset.axisMax, juce::dontSendNotification);
        zMinSlider.setValue(preset.axisMin, juce::dontSendNotification);
        zMaxSlider.setValue(preset.axisMax, juce::dontSendNotification);
    };

    addAndMakeVisible(visualizer);
    startTimerHz(30);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::paint(juce::Graphics& g)
{
    g.fillAll(background);

    juce::ColourGradient glow(accent.withAlpha(0.12f), 90.0f, 40.0f, juce::Colours::transparentBlack, 520.0f, 520.0f, true);
    g.setGradientFill(glow);
    g.fillEllipse(28.0f, 22.0f, 360.0f, 360.0f);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced(18);
    titleLabel.setBounds(0, 0, 0, 0);
    subtitleLabel.setBounds(0, 0, 0, 0);
    const auto compactControls = bounds.getWidth() < 860;

    if (compactControls)
    {
        auto controlsTop = bounds.removeFromTop(26);
        presetLabel.setBounds(controlsTop.removeFromLeft(40));
        presetSelector.setBounds(controlsTop.removeFromLeft(170));
        controlsTop.removeFromLeft(8);
        normalizeLabel.setBounds(controlsTop.removeFromLeft(54));
        normalizeSelector.setBounds(controlsTop);

        bounds.removeFromTop(6);

        auto controlsBottom = bounds.removeFromTop(26);
        zoomLabel.setBounds(controlsBottom.removeFromLeft(32));
        zoomSlider.setBounds(controlsBottom.removeFromLeft(controlsBottom.getWidth() / 2 - 10));
        controlsBottom.removeFromLeft(8);
        speedLabel.setBounds(controlsBottom.removeFromLeft(30));
        orbitSpeedSlider.setBounds(controlsBottom);

        bounds.removeFromTop(6);

        auto controlsThird = bounds.removeFromTop(26);
        glowLabel.setBounds(controlsThird.removeFromLeft(32));
        traceGlowSlider.setBounds(controlsThird.removeFromLeft(controlsThird.getWidth() / 2 - 10));
        controlsThird.removeFromLeft(8);
        decayLabel.setBounds(controlsThird.removeFromLeft(36));
        traceDecaySlider.setBounds(controlsThird);
    }
    else
    {
        auto controls = bounds.removeFromTop(26);
        presetLabel.setBounds(controls.removeFromLeft(40));
        presetSelector.setBounds(controls.removeFromLeft(190));
        controls.removeFromLeft(10);
        normalizeLabel.setBounds(controls.removeFromLeft(54));
        normalizeSelector.setBounds(controls.removeFromLeft(102));
        controls.removeFromLeft(10);
        zoomLabel.setBounds(controls.removeFromLeft(32));
        zoomSlider.setBounds(controls.removeFromLeft(128));
        controls.removeFromLeft(10);
        speedLabel.setBounds(controls.removeFromLeft(30));
        orbitSpeedSlider.setBounds(controls.removeFromLeft(128));

        bounds.removeFromTop(6);

        auto controlsSecondary = bounds.removeFromTop(26);
        glowLabel.setBounds(controlsSecondary.removeFromLeft(32));
        traceGlowSlider.setBounds(controlsSecondary.removeFromLeft(128));
        controlsSecondary.removeFromLeft(10);
        decayLabel.setBounds(controlsSecondary.removeFromLeft(36));
        traceDecaySlider.setBounds(controlsSecondary.removeFromLeft(128));
    }

    bounds.removeFromTop(8);
    auto axesRow = bounds.removeFromTop(24);
    auto placeAxisControl = [&](juce::Label& label, juce::Slider& slider) {
        label.setBounds(axesRow.removeFromLeft(28));
        slider.setBounds(axesRow.removeFromLeft(92));
        axesRow.removeFromLeft(6);
    };
    placeAxisControl(xMinLabel, xMinSlider);
    placeAxisControl(xMaxLabel, xMaxSlider);
    placeAxisControl(yMinLabel, yMinSlider);
    placeAxisControl(yMaxLabel, yMaxSlider);
    placeAxisControl(zMinLabel, zMinSlider);
    placeAxisControl(zMaxLabel, zMaxSlider);

    bounds.removeFromTop(10);
    visualizer.setBounds(bounds);
}

void MetriqVisualizerPrototypeAudioProcessorEditor::timerCallback()
{
    pluginProcessor.updateAnalyzer();
    orbitAngle += (float) orbitSpeedSlider.getValue() * 0.015f;
    visualizer.setSnapshot(
        pluginProcessor.getAnalyzerSnapshot(),
        presetSelector.getSelectedItemIndex(),
        (float) zoomSlider.getValue(),
        orbitAngle,
        normalizeSelector.getSelectedId() == 1
            ? VisualizerPanel::NormalizeMode::zscore
            : (normalizeSelector.getSelectedId() == 2
                ? VisualizerPanel::NormalizeMode::fixed
                : VisualizerPanel::NormalizeMode::hybrid),
        (float) traceGlowSlider.getValue(),
        (float) traceDecaySlider.getValue(),
        (float) xMinSlider.getValue(),
        (float) xMaxSlider.getValue(),
        (float) yMinSlider.getValue(),
        (float) yMaxSlider.getValue(),
        (float) zMinSlider.getValue(),
        (float) zMaxSlider.getValue());
}
