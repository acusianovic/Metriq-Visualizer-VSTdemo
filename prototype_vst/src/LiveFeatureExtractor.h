#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

class LiveFeatureExtractor
{
public:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int ringSize = fftSize * 8;
    static constexpr int hopSize = fftSize / 4;
    static constexpr int waveformPoints = 256;
    static constexpr int historyPoints = 192;
    static constexpr int melBands = 20;
    static constexpr int contrastBands = 6;

    struct Snapshot
    {
        std::array<float, waveformPoints> waveform {};
        std::array<float, historyPoints> rmsHistory {};
        std::array<float, historyPoints> zcrHistory {};
        std::array<float, historyPoints> centroidHistory {};
        std::array<float, historyPoints> bandwidthHistory {};
        std::array<float, historyPoints> rolloffHistory {};
        std::array<float, historyPoints> flatnessHistory {};
        std::array<float, historyPoints> fluxHistory {};
        std::array<float, historyPoints> onsetHistory {};
        std::array<float, historyPoints> dominantHzHistory {};
        std::array<float, historyPoints> pitchHzHistory {};
        std::array<float, historyPoints> chromaMeanHistory {};
        std::array<float, historyPoints> chromaEntropyHistory {};
        std::array<float, historyPoints> contrastHistory {};
        std::array<float, historyPoints> mfcc1History {};
        std::array<float, historyPoints> mfcc2History {};
        float rms = 0.0f;
        float zcr = 0.0f;
        float centroidHz = 0.0f;
        float bandwidthHz = 0.0f;
        float rolloffHz = 0.0f;
        float flatness = 0.0f;
        float spectralFlux = 0.0f;
        float onsetStrength = 0.0f;
        float dominantHz = 0.0f;
        float pitchHz = 0.0f;
        float chromaMean = 0.0f;
        float chromaEntropy = 0.0f;
        float spectralContrast = 0.0f;
        float mfcc1 = 0.0f;
        float mfcc2 = 0.0f;
        float peak = 0.0f;
        double sampleRate = 44100.0;
        int validHistoryPoints = 0;
        bool hasSignal = false;
    };

    LiveFeatureExtractor()
        : ringFifo(ringSize),
          ringData(1, ringSize),
          fft(fftOrder),
          window(fftSize, juce::dsp::WindowingFunction<float>::hann, true)
    {
        rollingFrame.resize(fftSize, 0.0f);
        fftInput.resize(fftSize * 2, 0.0f);
        hopScratch.resize(hopSize, 0.0f);
        prevMagnitudes.resize((size_t) (fftSize / 2), 0.0f);
        prevNormalizedMagnitudes.resize((size_t) (fftSize / 2), 0.0f);
        prevMelSpectrum.resize((size_t) melBands, 0.0f);
        melFilterBank.resize((size_t) melBands);
        dctMatrix.resize((size_t) 13);
        buildAnalysisTables();
    }

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
        buildAnalysisTables();
        clear();
        {
            const juce::SpinLock::ScopedLockType lock(snapshotLock);
            snapshot.sampleRate = sampleRate;
        }
    }

    void clear()
    {
        ringFifo.reset();
        ringData.clear();
        std::fill(rollingFrame.begin(), rollingFrame.end(), 0.0f);
        std::fill(fftInput.begin(), fftInput.end(), 0.0f);
        std::fill(hopScratch.begin(), hopScratch.end(), 0.0f);
        std::fill(prevMagnitudes.begin(), prevMagnitudes.end(), 0.0f);
        std::fill(prevNormalizedMagnitudes.begin(), prevNormalizedMagnitudes.end(), 0.0f);
        std::fill(prevMelSpectrum.begin(), prevMelSpectrum.end(), 0.0f);
        historyWriteIndex = 0;
        historySize = 0;
        previousStableFrame = {};
        hasStableFrame = false;
        snapshot = {};
        snapshot.sampleRate = sampleRate;
    }

    void pushAudioBlock(const juce::AudioBuffer<float>& buffer)
    {
        const auto numSamples = buffer.getNumSamples();
        if (numSamples <= 0)
            return;

        auto* ringWrite = ringData.getWritePointer(0);
        auto scope = ringFifo.write(numSamples);
        writeMono(buffer, 0, scope.startIndex1, scope.blockSize1, ringWrite);
        writeMono(buffer, scope.blockSize1, scope.startIndex2, scope.blockSize2, ringWrite);
    }

    void update()
    {
        while (ringFifo.getNumReady() >= hopSize)
        {
            auto* ringRead = ringData.getReadPointer(0);
            auto scope = ringFifo.read(hopSize);

            readMono(scope.startIndex1, scope.blockSize1, ringRead, hopScratch.data());
            if (scope.blockSize2 > 0)
                readMono(scope.startIndex2, scope.blockSize2, ringRead, hopScratch.data() + scope.blockSize1);

            shiftRollingFrame();
            for (int i = 0; i < hopSize; ++i)
                rollingFrame[(size_t) (fftSize - hopSize + i)] = hopScratch[(size_t) i];

            pushFeatureFrame(stabilizeFeatureFrame(computeFeatureFrame()));
            rebuildSnapshot();
        }
    }

    Snapshot getSnapshot() const
    {
        const juce::SpinLock::ScopedLockType lock(snapshotLock);
        return snapshot;
    }

private:
    static constexpr float minSignalRms = 1.0e-4f;

    struct FeatureFrame
    {
        float rms = 0.0f;
        float zcr = 0.0f;
        float centroidHz = 0.0f;
        float bandwidthHz = 0.0f;
        float rolloffHz = 0.0f;
        float flatness = 0.0f;
        float spectralFlux = 0.0f;
        float onsetStrength = 0.0f;
        float dominantHz = 0.0f;
        float pitchHz = 0.0f;
        float chromaMean = 0.0f;
        float chromaEntropy = 0.0f;
        float spectralContrast = 0.0f;
        float mfcc1 = 0.0f;
        float mfcc2 = 0.0f;
        float peak = 0.0f;
    };

    static float ema(float previous, float current, float alpha)
    {
        alpha = juce::jlimit(0.0f, 1.0f, alpha);
        return previous + alpha * (current - previous);
    }

    static float clampStep(float previous, float current, float maxStep)
    {
        if (maxStep <= 0.0f)
            return current;
        return previous + juce::jlimit(-maxStep, maxStep, current - previous);
    }

    static float clampRatioStep(float previous, float current, float maxRatioPerFrame)
    {
        if (previous <= 1.0e-6f || current <= 1.0e-6f || maxRatioPerFrame <= 1.0f)
            return current;
        const auto low = previous / maxRatioPerFrame;
        const auto high = previous * maxRatioPerFrame;
        return juce::jlimit(low, high, current);
    }

    FeatureFrame stabilizeFeatureFrame(const FeatureFrame& raw)
    {
        FeatureFrame stable = raw;

        if (! hasStableFrame)
        {
            if (stable.rms < minSignalRms)
            {
                stable.pitchHz = 0.0f;
                stable.dominantHz = 0.0f;
            }
            previousStableFrame = stable;
            hasStableFrame = true;
            return stable;
        }

        const auto& prev = previousStableFrame;
        const auto weakSignal = raw.rms < minSignalRms || raw.peak < 3.0e-4f;

        stable.rms = ema(prev.rms, raw.rms, 0.22f);
        stable.zcr = ema(prev.zcr, raw.zcr, 0.20f);
        stable.centroidHz = clampRatioStep(prev.centroidHz, ema(prev.centroidHz, raw.centroidHz, 0.14f), 1.10f);
        stable.bandwidthHz = clampRatioStep(prev.bandwidthHz, ema(prev.bandwidthHz, raw.bandwidthHz, 0.16f), 1.14f);
        stable.rolloffHz = clampRatioStep(prev.rolloffHz, ema(prev.rolloffHz, raw.rolloffHz, 0.16f), 1.16f);
        stable.flatness = ema(prev.flatness, raw.flatness, 0.18f);
        stable.spectralFlux = clampStep(prev.spectralFlux, ema(prev.spectralFlux, raw.spectralFlux, 0.16f), 0.08f);
        stable.onsetStrength = clampStep(prev.onsetStrength, ema(prev.onsetStrength, raw.onsetStrength, 0.14f), 0.18f);
        stable.chromaMean = ema(prev.chromaMean, raw.chromaMean, 0.18f);
        stable.chromaEntropy = ema(prev.chromaEntropy, raw.chromaEntropy, 0.16f);
        stable.spectralContrast = ema(prev.spectralContrast, raw.spectralContrast, 0.16f);
        stable.mfcc1 = clampStep(prev.mfcc1, ema(prev.mfcc1, raw.mfcc1, 0.20f), 6.0f);
        stable.mfcc2 = clampStep(prev.mfcc2, ema(prev.mfcc2, raw.mfcc2, 0.20f), 6.0f);
        stable.peak = juce::jmax(raw.peak, prev.peak * 0.82f);

        if (weakSignal)
        {
            stable.pitchHz = prev.pitchHz * 0.985f;
            stable.dominantHz = prev.dominantHz * 0.99f;
            stable.spectralFlux *= 0.78f;
            stable.onsetStrength *= 0.72f;
        }
        else
        {
            auto rawPitch = raw.pitchHz;
            if (rawPitch <= 1.0f)
                rawPitch = prev.pitchHz;
            rawPitch = clampRatioStep(prev.pitchHz, rawPitch, 1.16f);
            stable.pitchHz = ema(prev.pitchHz, rawPitch, 0.12f);

            auto rawDominant = raw.dominantHz;
            if (rawDominant <= 1.0f)
                rawDominant = prev.dominantHz;
            rawDominant = clampRatioStep(prev.dominantHz, rawDominant, 1.22f);
            stable.dominantHz = ema(prev.dominantHz, rawDominant, 0.18f);
        }

        if (stable.pitchHz < 1.0f)
            stable.pitchHz = 0.0f;
        if (stable.dominantHz < 1.0f)
            stable.dominantHz = 0.0f;

        previousStableFrame = stable;
        return stable;
    }

    static float hzToMel(float hz)
    {
        return 2595.0f * std::log10(1.0f + hz / 700.0f);
    }

    static float melToHz(float mel)
    {
        return 700.0f * (std::pow(10.0f, mel / 2595.0f) - 1.0f);
    }

    static float safeLog(float value)
    {
        return std::log(std::max(value, 1.0e-8f));
    }

    void buildAnalysisTables()
    {
        const auto nyquist = (float) (sampleRate * 0.5);
        const auto minMel = hzToMel(20.0f);
        const auto maxMel = hzToMel(juce::jmax(1000.0f, nyquist));

        std::vector<float> melPoints((size_t) melBands + 2u, 0.0f);
        for (int i = 0; i < melBands + 2; ++i)
            melPoints[(size_t) i] = melToHz(juce::jmap((float) i, 0.0f, (float) (melBands + 1), minMel, maxMel));

        for (auto& band : melFilterBank)
            band.assign((size_t) (fftSize / 2), 0.0f);

        for (int band = 0; band < melBands; ++band)
        {
            const auto leftHz = melPoints[(size_t) band];
            const auto centerHz = melPoints[(size_t) band + 1u];
            const auto rightHz = melPoints[(size_t) band + 2u];

            for (int bin = 1; bin < fftSize / 2; ++bin)
            {
                const auto hz = (float) bin * (float) sampleRate / (float) fftSize;
                float weight = 0.0f;
                if (hz >= leftHz && hz <= centerHz && centerHz > leftHz)
                    weight = (hz - leftHz) / (centerHz - leftHz);
                else if (hz > centerHz && hz <= rightHz && rightHz > centerHz)
                    weight = (rightHz - hz) / (rightHz - centerHz);

                melFilterBank[(size_t) band][(size_t) bin] = juce::jlimit(0.0f, 1.0f, weight);
            }
        }

        for (int coeff = 0; coeff < 13; ++coeff)
        {
            dctMatrix[(size_t) coeff].assign((size_t) melBands, 0.0f);
            for (int band = 0; band < melBands; ++band)
            {
                dctMatrix[(size_t) coeff][(size_t) band] = std::cos(
                    juce::MathConstants<float>::pi * (float) coeff * ((float) band + 0.5f) / (float) melBands);
            }
        }
    }

    void writeMono(const juce::AudioBuffer<float>& buffer, int sourceOffset, int destOffset, int count, float* dest)
    {
        if (count <= 0)
            return;

        const auto channels = juce::jmax(1, buffer.getNumChannels());
        for (int sample = 0; sample < count; ++sample)
        {
            float mixed = 0.0f;
            for (int channel = 0; channel < channels; ++channel)
                mixed += buffer.getSample(channel, sample + sourceOffset);
            dest[destOffset + sample] = mixed / (float) channels;
        }
    }

    void readMono(int start, int count, const float* source, float* dest)
    {
        if (count <= 0)
            return;
        juce::FloatVectorOperations::copy(dest, source + start, count);
    }

    void shiftRollingFrame()
    {
        std::move(rollingFrame.begin() + hopSize, rollingFrame.end(), rollingFrame.begin());
    }

    FeatureFrame computeFeatureFrame()
    {
        FeatureFrame frame;
        const auto bins = fftSize / 2;
        std::array<float, 12> chroma {};
        std::array<float, melBands> melSpectrum {};
        std::vector<float> magnitudes((size_t) bins, 0.0f);
        std::vector<float> normalizedMagnitudes((size_t) bins, 0.0f);
        std::vector<float> powerSpectrum((size_t) bins, 0.0f);

        double sumSquares = 0.0;
        int zeroCrossings = 0;
        for (int i = 0; i < fftSize; ++i)
        {
            const auto value = rollingFrame[(size_t) i];
            frame.peak = juce::jmax(frame.peak, std::abs(value));
            sumSquares += (double) value * (double) value;
            if (i > 0)
            {
                const auto previous = rollingFrame[(size_t) (i - 1)];
                if ((value >= 0.0f) != (previous >= 0.0f))
                    ++zeroCrossings;
            }
            fftInput[(size_t) i] = value;
        }
        std::fill(fftInput.begin() + fftSize, fftInput.end(), 0.0f);

        frame.rms = std::sqrt((float) (sumSquares / (double) fftSize));
        frame.zcr = (float) zeroCrossings / (float) fftSize;

        window.multiplyWithWindowingTable(fftInput.data(), fftSize);
        fft.performFrequencyOnlyForwardTransform(fftInput.data());

        double weightedFrequency = 0.0;
        double magnitudeSum = 0.0;
        double powerSum = 0.0;
        double flatnessGeo = 0.0;
        int dominantBin = 1;
        float dominantMagnitude = 0.0f;

        for (int bin = 1; bin < bins; ++bin)
        {
            const auto magnitude = juce::jmax(fftInput[(size_t) bin], 0.0f);
            const auto power = magnitude * magnitude;
            const auto hz = (float) bin * (float) sampleRate / (float) fftSize;

            magnitudes[(size_t) bin] = magnitude;
            powerSpectrum[(size_t) bin] = power;

            magnitudeSum += magnitude;
            powerSum += power;
            weightedFrequency += magnitude * (double) hz;
            flatnessGeo += safeLog(magnitude);

            if (magnitude > dominantMagnitude)
            {
                dominantMagnitude = magnitude;
                dominantBin = bin;
            }
        }

        if (magnitudeSum > 1.0e-9)
            frame.centroidHz = (float) (weightedFrequency / magnitudeSum);

        double bandwidthAccum = 0.0;
        double cumulativePower = 0.0;
        const auto rolloffTarget = powerSum * 0.85;
        for (int bin = 1; bin < bins; ++bin)
        {
            const auto hz = (float) bin * (float) sampleRate / (float) fftSize;
            bandwidthAccum += magnitudes[(size_t) bin] * std::pow((double) hz - frame.centroidHz, 2.0);
            cumulativePower += powerSpectrum[(size_t) bin];
            if (frame.rolloffHz <= 0.0f && cumulativePower >= rolloffTarget)
                frame.rolloffHz = hz;
        }

        if (magnitudeSum > 1.0e-9)
            frame.bandwidthHz = (float) std::sqrt(bandwidthAccum / magnitudeSum);

        if (magnitudeSum > 1.0e-9)
            frame.flatness = (float) (std::exp(flatnessGeo / (double) (bins - 1)) / (magnitudeSum / (double) (bins - 1)));

        const auto magnitudeNorm = std::sqrt((float) powerSum);
        if (magnitudeNorm > 1.0e-9f)
        {
            for (int bin = 1; bin < bins; ++bin)
                normalizedMagnitudes[(size_t) bin] = magnitudes[(size_t) bin] / magnitudeNorm;
        }

        double fluxAccum = 0.0;
        for (int bin = 1; bin < bins; ++bin)
        {
            const auto diff = normalizedMagnitudes[(size_t) bin] - prevNormalizedMagnitudes[(size_t) bin];
            fluxAccum += diff * diff;
            prevNormalizedMagnitudes[(size_t) bin] = normalizedMagnitudes[(size_t) bin];
            prevMagnitudes[(size_t) bin] = magnitudes[(size_t) bin];
        }
        frame.spectralFlux = std::sqrt((float) fluxAccum);

        frame.dominantHz = (float) dominantBin * (float) sampleRate / (float) fftSize;
        frame.pitchHz = estimatePitchHz(frame.rms);
        if (frame.pitchHz <= 0.0f)
            frame.pitchHz = refinePeakFrequency(magnitudes, dominantBin);

        const auto bandEdges = std::array<float, contrastBands + 1> { 40.0f, 120.0f, 320.0f, 800.0f, 2000.0f, 5000.0f, (float) (sampleRate * 0.5) };
        float contrastSum = 0.0f;
        int contrastCount = 0;

        for (int band = 0; band < contrastBands; ++band)
        {
            std::vector<float> bandMagnitudes;
            for (int bin = 1; bin < bins; ++bin)
            {
                const auto hz = (float) bin * (float) sampleRate / (float) fftSize;
                if (hz >= bandEdges[(size_t) band] && hz < bandEdges[(size_t) band + 1u])
                    bandMagnitudes.push_back(magnitudes[(size_t) bin]);
            }

            if (! bandMagnitudes.empty())
            {
                std::sort(bandMagnitudes.begin(), bandMagnitudes.end());
                const auto lowIndex = (size_t) juce::jlimit(0, (int) bandMagnitudes.size() - 1, (int) (bandMagnitudes.size() * 0.1f));
                const auto highIndex = (size_t) juce::jlimit(0, (int) bandMagnitudes.size() - 1, (int) (bandMagnitudes.size() * 0.9f));
                contrastSum += safeLog(1.0f + bandMagnitudes[highIndex]) - safeLog(1.0f + bandMagnitudes[lowIndex]);
                ++contrastCount;
            }
        }
        if (contrastCount > 0)
            frame.spectralContrast = contrastSum / (float) contrastCount;

        for (int band = 0; band < melBands; ++band)
        {
            float energy = 0.0f;
            for (int bin = 1; bin < bins; ++bin)
                energy += melFilterBank[(size_t) band][(size_t) bin] * powerSpectrum[(size_t) bin];
            melSpectrum[(size_t) band] = 10.0f * safeLog(energy + 1.0e-6f);
        }

        float onsetAccum = 0.0f;
        for (int band = 0; band < melBands; ++band)
        {
            const auto diff = melSpectrum[(size_t) band] - prevMelSpectrum[(size_t) band];
            if (diff > 0.0f)
                onsetAccum += diff;
            prevMelSpectrum[(size_t) band] = melSpectrum[(size_t) band];
        }
        frame.onsetStrength = onsetAccum / (float) melBands;

        float mfcc1 = 0.0f;
        float mfcc2 = 0.0f;
        for (int coeff = 0; coeff < 13; ++coeff)
        {
            float value = 0.0f;
            for (int band = 0; band < melBands; ++band)
                value += dctMatrix[(size_t) coeff][(size_t) band] * melSpectrum[(size_t) band];
            if (coeff == 1)
                mfcc1 = value;
            if (coeff == 2)
                mfcc2 = value;
        }
        frame.mfcc1 = mfcc1;
        frame.mfcc2 = mfcc2;

        float chromaSum = 0.0f;
        for (int bin = 1; bin < bins; ++bin)
        {
            const auto hz = (float) bin * (float) sampleRate / (float) fftSize;
            if (hz < 40.0f || hz > 5000.0f)
                continue;

            const auto midi = 69.0f + 12.0f * std::log2(hz / 440.0f);
            const auto note = ((int) std::lround(midi) % 12 + 12) % 12;
            chroma[(size_t) note] += magnitudes[(size_t) bin];
            chromaSum += magnitudes[(size_t) bin];
        }

        if (chromaSum > 1.0e-9f)
        {
            frame.chromaMean = std::accumulate(chroma.begin(), chroma.end(), 0.0f) / (float) chroma.size();
            float entropy = 0.0f;
            for (const auto value : chroma)
            {
                const auto p = value / chromaSum;
                if (p > 1.0e-8f)
                    entropy -= p * std::log2(p);
            }
            frame.chromaEntropy = entropy;
        }

        return frame;
    }

    float refinePeakFrequency(const std::vector<float>& magnitudes, int dominantBin) const
    {
        const auto bins = (int) magnitudes.size();
        if (dominantBin <= 0 || dominantBin >= bins - 1)
            return (float) dominantBin * (float) sampleRate / (float) fftSize;

        const auto left = safeLog(magnitudes[(size_t) dominantBin - 1] + 1.0e-6f);
        const auto center = safeLog(magnitudes[(size_t) dominantBin] + 1.0e-6f);
        const auto right = safeLog(magnitudes[(size_t) dominantBin + 1] + 1.0e-6f);
        const auto denom = left - 2.0f * center + right;
        float offset = 0.0f;
        if (std::abs(denom) > 1.0e-6f)
            offset = 0.5f * (left - right) / denom;
        const auto interpolatedBin = (float) dominantBin + juce::jlimit(-0.5f, 0.5f, offset);
        return interpolatedBin * (float) sampleRate / (float) fftSize;
    }

    float estimatePitchHz(float rmsValue) const
    {
        if (sampleRate <= 0.0 || rmsValue < 1.0e-4f)
            return 0.0f;

        const auto minHz = 50.0f;
        const auto maxHz = (float) std::min(sampleRate * 0.5 - 50.0, 2000.0);
        if (maxHz <= minHz)
            return 0.0f;

        const auto minLag = juce::jlimit(2, fftSize / 2, (int) std::floor(sampleRate / maxHz));
        const auto maxLag = juce::jlimit(minLag + 1, fftSize - 2, (int) std::ceil(sampleRate / minHz));
        if (maxLag <= minLag)
            return 0.0f;

        std::vector<float> difference((size_t) (maxLag + 1), 0.0f);
        for (int tau = minLag; tau <= maxLag; ++tau)
        {
            double sum = 0.0;
            for (int i = 0; i < fftSize - tau; ++i)
            {
                const auto diff = rollingFrame[(size_t) i] - rollingFrame[(size_t) (i + tau)];
                sum += (double) diff * (double) diff;
            }
            difference[(size_t) tau] = (float) sum;
        }

        std::vector<float> cmndf((size_t) (maxLag + 1), 1.0f);
        double runningSum = 0.0;
        for (int tau = 1; tau <= maxLag; ++tau)
        {
            runningSum += difference[(size_t) tau];
            if (tau >= minLag && runningSum > 1.0e-9)
                cmndf[(size_t) tau] = difference[(size_t) tau] * (float) tau / (float) runningSum;
        }

        constexpr float threshold = 0.14f;
        int bestLag = 0;
        for (int tau = minLag; tau < maxLag; ++tau)
        {
            if (cmndf[(size_t) tau] < threshold)
            {
                bestLag = tau;
                while (bestLag + 1 <= maxLag && cmndf[(size_t) (bestLag + 1)] <= cmndf[(size_t) bestLag])
                    ++bestLag;
                break;
            }
        }

        if (bestLag == 0)
        {
            auto bestValue = 1.0f;
            for (int tau = minLag; tau <= maxLag; ++tau)
            {
                if (cmndf[(size_t) tau] < bestValue)
                {
                    bestValue = cmndf[(size_t) tau];
                    bestLag = tau;
                }
            }
        }

        if (bestLag <= minLag || bestLag >= maxLag)
            return 0.0f;

        const auto left = cmndf[(size_t) bestLag - 1];
        const auto center = cmndf[(size_t) bestLag];
        const auto right = cmndf[(size_t) bestLag + 1];
        const auto denom = left - 2.0f * center + right;
        float offset = 0.0f;
        if (std::abs(denom) > 1.0e-6f)
            offset = 0.5f * (left - right) / denom;
        const auto lag = (float) bestLag + juce::jlimit(-0.5f, 0.5f, offset);
        if (lag <= 0.0f)
            return 0.0f;
        return (float) sampleRate / lag;
    }

    void pushFeatureFrame(const FeatureFrame& frame)
    {
        featureHistory[(size_t) historyWriteIndex] = frame;
        historyWriteIndex = (historyWriteIndex + 1) % historyPoints;
        historySize = juce::jmin(historySize + 1, historyPoints);
    }

    template <typename Member>
    void copyHistory(std::array<float, historyPoints>& dest, Member member) const
    {
        dest.fill(0.0f);
        const auto start = (historyWriteIndex - historySize + historyPoints) % historyPoints;
        for (int i = 0; i < historySize; ++i)
        {
            const auto index = (start + i) % historyPoints;
            dest[(size_t) i] = featureHistory[(size_t) index].*member;
        }
    }

    void rebuildSnapshot()
    {
        Snapshot next;
        next.sampleRate = sampleRate;
        next.validHistoryPoints = historySize;

        copyHistory(next.rmsHistory, &FeatureFrame::rms);
        copyHistory(next.zcrHistory, &FeatureFrame::zcr);
        copyHistory(next.centroidHistory, &FeatureFrame::centroidHz);
        copyHistory(next.bandwidthHistory, &FeatureFrame::bandwidthHz);
        copyHistory(next.rolloffHistory, &FeatureFrame::rolloffHz);
        copyHistory(next.flatnessHistory, &FeatureFrame::flatness);
        copyHistory(next.fluxHistory, &FeatureFrame::spectralFlux);
        copyHistory(next.onsetHistory, &FeatureFrame::onsetStrength);
        copyHistory(next.dominantHzHistory, &FeatureFrame::dominantHz);
        copyHistory(next.pitchHzHistory, &FeatureFrame::pitchHz);
        copyHistory(next.chromaMeanHistory, &FeatureFrame::chromaMean);
        copyHistory(next.chromaEntropyHistory, &FeatureFrame::chromaEntropy);
        copyHistory(next.contrastHistory, &FeatureFrame::spectralContrast);
        copyHistory(next.mfcc1History, &FeatureFrame::mfcc1);
        copyHistory(next.mfcc2History, &FeatureFrame::mfcc2);

        for (int i = 0; i < waveformPoints; ++i)
        {
            const auto index = juce::jlimit(0, fftSize - 1, (i * fftSize) / waveformPoints);
            next.waveform[(size_t) i] = rollingFrame[(size_t) index];
        }

        if (historySize > 0)
        {
            const auto latestIndex = (historyWriteIndex - 1 + historyPoints) % historyPoints;
            const auto& latest = featureHistory[(size_t) latestIndex];
            next.rms = latest.rms;
            next.zcr = latest.zcr;
            next.centroidHz = latest.centroidHz;
            next.bandwidthHz = latest.bandwidthHz;
            next.rolloffHz = latest.rolloffHz;
            next.flatness = latest.flatness;
            next.spectralFlux = latest.spectralFlux;
            next.onsetStrength = latest.onsetStrength;
            next.dominantHz = latest.dominantHz;
            next.pitchHz = latest.pitchHz;
            next.chromaMean = latest.chromaMean;
            next.chromaEntropy = latest.chromaEntropy;
            next.spectralContrast = latest.spectralContrast;
            next.mfcc1 = latest.mfcc1;
            next.mfcc2 = latest.mfcc2;
            next.peak = latest.peak;
            next.hasSignal = latest.peak > 1.0e-4f;
        }

        const juce::SpinLock::ScopedLockType lock(snapshotLock);
        snapshot = next;
    }

    double sampleRate = 44100.0;
    juce::AbstractFifo ringFifo;
    juce::AudioBuffer<float> ringData;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    mutable juce::SpinLock snapshotLock;
    Snapshot snapshot;
    std::array<FeatureFrame, historyPoints> featureHistory {};
    FeatureFrame previousStableFrame {};
    std::vector<float> rollingFrame;
    std::vector<float> fftInput;
    std::vector<float> hopScratch;
    std::vector<float> prevMagnitudes;
    std::vector<float> prevNormalizedMagnitudes;
    std::vector<float> prevMelSpectrum;
    std::vector<std::vector<float>> melFilterBank;
    std::vector<std::vector<float>> dctMatrix;
    bool hasStableFrame = false;
    int historyWriteIndex = 0;
    int historySize = 0;
};
