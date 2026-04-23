#pragma once

#include <algorithm>
#include <array>
#include <cmath>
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
    static constexpr int energyPoints = 160;

    struct Snapshot
    {
        std::array<float, waveformPoints> waveform {};
        std::array<float, energyPoints> energyTrail {};
        float rms = 0.0f;
        float centroidHz = 0.0f;
        float dominantHz = 0.0f;
        float peak = 0.0f;
        double sampleRate = 44100.0;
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
    }

    void prepare(double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;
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
        samplesSeen = 0;
        energyWriteIndex = 0;
        Snapshot fresh;
        fresh.sampleRate = sampleRate;
        const juce::SpinLock::ScopedLockType lock(snapshotLock);
        snapshot = fresh;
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

            samplesSeen += hopSize;
            computeSnapshot();
        }
    }

    Snapshot getSnapshot() const
    {
        const juce::SpinLock::ScopedLockType lock(snapshotLock);
        return snapshot;
    }

private:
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

    void computeSnapshot()
    {
        Snapshot next;
        next.sampleRate = sampleRate;
        next.peak = 0.0f;

        double energy = 0.0;
        for (int i = 0; i < fftSize; ++i)
        {
            const auto value = rollingFrame[(size_t) i];
            next.peak = juce::jmax(next.peak, std::abs(value));
            energy += (double) value * (double) value;
        }

        next.rms = std::sqrt((float) (energy / (double) fftSize));
        next.hasSignal = next.peak > 1.0e-4f;

        downsampleWaveform(next.waveform);
        updateEnergyTrail(next.energyTrail, next.rms);
        computeSpectrum(next);

        const juce::SpinLock::ScopedLockType lock(snapshotLock);
        snapshot = next;
    }

    void downsampleWaveform(std::array<float, waveformPoints>& dest) const
    {
        for (int i = 0; i < waveformPoints; ++i)
        {
            const auto index = juce::jlimit(0, fftSize - 1, (i * fftSize) / waveformPoints);
            dest[(size_t) i] = rollingFrame[(size_t) index];
        }
    }

    void updateEnergyTrail(std::array<float, energyPoints>& dest, float rmsValue)
    {
        if (samplesSeen == hopSize)
            energyHistory.fill(0.0f);

        energyHistory[(size_t) energyWriteIndex] = juce::jlimit(0.0f, 1.0f, rmsValue * 4.0f);
        energyWriteIndex = (energyWriteIndex + 1) % energyPoints;

        for (int i = 0; i < energyPoints; ++i)
        {
            const auto src = (energyWriteIndex + i) % energyPoints;
            dest[(size_t) i] = energyHistory[(size_t) src];
        }
    }

    void computeSpectrum(Snapshot& next)
    {
        std::fill(fftInput.begin(), fftInput.end(), 0.0f);
        for (int i = 0; i < fftSize; ++i)
            fftInput[(size_t) i] = rollingFrame[(size_t) i];

        window.multiplyWithWindowingTable(fftInput.data(), fftSize);
        fft.performFrequencyOnlyForwardTransform(fftInput.data());

        const int bins = fftSize / 2;
        double weighted = 0.0;
        double total = 0.0;
        int dominantBin = 0;
        float dominantValue = 0.0f;

        for (int bin = 1; bin < bins; ++bin)
        {
            const auto magnitude = juce::jmax(0.0f, fftInput[(size_t) bin]);
            total += magnitude;
            weighted += magnitude * (double) bin;
            if (magnitude > dominantValue)
            {
                dominantValue = magnitude;
                dominantBin = bin;
            }
        }

        if (total > 1.0e-9)
        {
            const auto binWidth = (float) (sampleRate / (double) fftSize);
            next.centroidHz = (float) ((weighted / total) * (double) binWidth);
            next.dominantHz = (float) dominantBin * binWidth;
        }
    }

    double sampleRate = 44100.0;
    juce::AbstractFifo ringFifo;
    juce::AudioBuffer<float> ringData;
    juce::dsp::FFT fft;
    juce::dsp::WindowingFunction<float> window;
    mutable juce::SpinLock snapshotLock;
    Snapshot snapshot;
    std::vector<float> rollingFrame;
    std::vector<float> fftInput;
    std::vector<float> hopScratch;
    std::array<float, energyPoints> energyHistory {};
    int samplesSeen = 0;
    int energyWriteIndex = 0;
};
